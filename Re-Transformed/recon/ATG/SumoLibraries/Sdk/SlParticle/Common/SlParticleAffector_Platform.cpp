#include "SlParticleAffector_Platform.h"
#include "SlMemory/Common/SlMemory.h"
#include "SlParticleAffectorClasses.h"
#include "SlParticleContainer.h"
#include "SlMaths/Common/SlSimd.h"
#include "SlMaths/Common/SlVector4.h"
#include "SlParticleAffector.h"
#include "SlParticle.h"
#include "SlMaths/Common/SlMatrix4Helpers.h"
#include <math.h>

namespace
{
	typedef SlSimdMath::SlVector4 Vec4;
	typedef SlParticleAffectorTaskData AffectorTaskData;

	const float kGravity = -9.8f;
	const float kMinCollisionStep = 0.008333334f;
}

// The turbulance affector's task (ms_AffectorThreadFuncs[2]): each particle samples a 3D value
// noise lattice (the four 256-entry tables, one per lane, hashed through the
// byte tables) at the definition's offset plus the instance's
// drifting velocity and position, minus its position scaled by the definition's
// frequency; the trilinear sample times the strength, the definition's amount
// and the frame time is added to the velocity.
extern const float g_SlParticle_NoiseTable1[256] =
{
#include "program_tables/g_SlParticle_NoiseTable1.inc"
}; // 0x009F4A08

extern const float g_SlParticle_NoiseTable2[256] =
{
#include "program_tables/g_SlParticle_NoiseTable2.inc"
}; // 0x009F4E08

extern const float g_SlParticle_NoiseTable3[256] =
{
#include "program_tables/g_SlParticle_NoiseTable3.inc"
}; // 0x009F5208

extern const unsigned char g_SlParticle_NoiseHashY[256] =
{
#include "program_tables/g_SlParticle_NoiseHashY.inc"
};  // 0x009F5608

extern const unsigned char g_SlParticle_NoiseHashZ[256] =
{
#include "program_tables/g_SlParticle_NoiseHashZ.inc"
}; // 0x009F5708

// the falloff with distance over a range to a power (1 when there is no range)
SlSimdMath::SlVector4 GetFalloff(float distance, float range, float exponent)
{
	SlSimdMath::SlVector4 falloff;
	if (range > 0.0f)
	{
		const float f = 1.0f - distance / range > 0.0f ? 1.0f - distance / range : 0.0f;
		SlSimdMath::SlVec::Splat(static_cast<float>(pow(f, exponent))).Store(falloff);
	}
	else
	{
		SlSimdMath::SlVec(g_SlVector4_One).Store(falloff);
	}
	return falloff;
}

// where a ray (origin + t * direction) first meets a sphere; false when it misses
static bool SlParticle_RaySphere(const SlSimdMath::SlVector4& origin, const SlSimdMath::SlVector4& centre, float radius, const SlSimdMath::SlVector4& direction, float* t)
{
	using namespace SlSimdMath;
	const SlVec d = SlVec(origin) - SlVec(centre);
	const float c = LengthSq3(d).X();
	const float a = LengthSq3(SlVec(direction)).X();
	const float b = Dot3(SlVec(direction), d).X() * 2.0f;
	const float discriminant = b * b - 4.0f * a * (c - radius * radius);
	if (discriminant < 0.0f)
	{
		return false;
	}
	if (discriminant > 0.0f)
	{
		if (t != 0)
		{
			const float q = 0.5f / a;
			const float root = sqrtf(discriminant);
			*t = q * (root - b) < q * (-b - root) ? q * (root - b) : q * (-b - root);
		}
		return true;
	}
	if (t != 0)
	{
		*t = b * 0.5f;
	}
	return true;
}

// the plane through three points (normal from the first two edges, then the distance)
void SlParticlePlane::FromPoints(const SlSimdMath::SlVector4& p0, const SlSimdMath::SlVector4& p1, const SlSimdMath::SlVector4& p2)
{
	using namespace SlSimdMath;
	const SlVec normal = Cross3(SlVec(p1) - SlVec(p0), SlVec(p2) - SlVec(p1));
	const SlVec unit = (1.0f / Sqrt(LengthSq3(normal)).X()) * normal;
	unit.Store(m_plane);
	SetW(unit, SlVec(g_SlVector4_Zero) - SplatX(Dot3(SlVec(p0), unit))).Store(m_plane);
}

// a point's signed distance from the plane, in every lane
void SlParticlePlane::Distance(const SlSimdMath::SlVector4& point, SlSimdMath::SlVector4* distance) const
{
	using namespace SlSimdMath;
	const SlVec d = SplatX(Dot3(SlVec(point), SlVec(m_plane)));
	d.Store(*distance);
	(SplatX(SplatW(SlVec(m_plane))) + d).Store(*distance);
}

// where a ray (from a point relative to the plane) meets it, coming from its front; false when
// it runs along it or away
int SlParticlePlane::RayIntersect(float* t, const SlSimdMath::SlVector4& origin, const SlSimdMath::SlVector4& direction) const
{
	using namespace SlSimdMath;
	const SlVec plane(m_plane);
	const SlVec approach = SplatX(Dot3(SlVec(g_SlVector4_Zero) - SlVec(direction), plane));
	const float closing = approach.X();
	if (closing < 1e-06f)
	{
		return 0;
	}
	*t = (SplatX(Dot3(SetW(SlVec(origin), SlVec(g_SlVector4_One)), plane)) / approach).X();
	return 1;
}

// the basic affector's task (data: the container, the affector): 1 when the buffer has no particles
unsigned int SlParticle_AffectorTask_Basic(void* data)
{
	using namespace SlSimdMath;
	const SlParticleContainer* const container = static_cast<const AffectorTaskData*>(data)->m_pContainer;
	const SlInstanceParticleAffector* const affector = static_cast<const AffectorTaskData*>(data)->m_pAffector;
	const float dt = container->m_dt;
	const SlDefinitionParticleAffector_Basic* const definition = static_cast<const SlDefinitionParticleAffector_Basic*>(affector->m_pDefinition.Get());
	const SlVec step(dt, dt, dt, 0.0f);
	const SlVec strength = SlVec::Splat(affector->m_strength);
	const SlParticleContainerBuffer& buffer = container->m_buffers[g_SlParticle_BufferIndex.Get()];
	if (buffer.m_streams[kStream_Age] == 0)
	{
		return 1;
	}
	const Vec4* const positions = static_cast<Vec4*>(buffer.m_streams[kStream_Position]);
	Vec4* const velocities = static_cast<Vec4*>(buffer.m_streams[kStream_Velocity]);
	Vec4* const end = velocities + buffer.m_count;
	const Vec4& centre = affector->m_transform.row[3];
	switch (definition->m_kind)
	{
	case SlParticleAffectorForce_Gravity:
	{
		const SlVec gravity = SlVec(0.0f, affector->m_strength * kGravity, 0.0f, 0.0f) * step;
		for (Vec4* v = velocities; v != end; ++v)
		{
			(gravity + SlVec(*v)).Store(*v);
		}
		return 0;
	}
	case SlParticleAffectorForce_Direction:
	{
		const SlVec force = SlVec(affector->m_transform.row[2]) * strength;
		switch (definition->m_tuning.m_falloff)
		{
		case SlParticleAffectorFalloff_None:
			for (Vec4* v = velocities; v != end; ++v)
			{
				(force * step + SlVec(*v)).Store(*v);
			}
			return 0;
		case SlParticleAffectorFalloff_Default:
		{
			const SlVec zero = SlVec::Zero();
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				const SlVec d = SetW(SlVec(*p) - SlVec(centre), SlVec(g_SlVector4_Zero));
				SlVec f = force;
				if ((MoveMask(CmpEq(zero, d)) & 7) != 7)
				{
					const Vec4 falloff = GetFalloff(SplatX(Sqrt(LengthSq3(d))).X(), definition->m_tuning.m_range, definition->m_tuning.m_falloffExponent);
					f = SlVec(falloff) * force;
				}
				(f * step + SlVec(*v)).Store(*v);
			}
			return 0;
		}
		case SlParticleAffectorFalloff_DSqrd:
		{
			const SlVec zero = SlVec::Zero();
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				const SlVec d = SetW(SlVec(*p) - SlVec(centre), SlVec(g_SlVector4_Zero));
				if ((MoveMask(CmpEq(zero, d)) & 7) != 7)
				{
					const SlVec inv = SplatX(InvLength(LengthSq3(d)));
					(inv * inv * force * step + SlVec(*v)).Store(*v);
				}
			}
			return 0;
		}
		default:
			return 0;
		}
	}
	case SlParticleAffectorForce_Point:
		switch (definition->m_tuning.m_falloff)
		{
		case SlParticleAffectorFalloff_None:
		{
			const SlVec zero = SlVec::Zero();
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				const SlVec d = SetW(SlVec(*p) - SlVec(centre), SlVec(g_SlVector4_Zero));
				if ((MoveMask(CmpEq(zero, d)) & 7) != 7)
				{
					const SlVec inv = SplatX(InvLength(LengthSq3(d)));
					(inv * d * strength * step + SlVec(*v)).Store(*v);
				}
			}
			return 0;
		}
		case SlParticleAffectorFalloff_Default:
		{
			const SlVec zero = SlVec::Zero();
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				const SlVec d = SetW(SlVec(*p) - SlVec(centre), SlVec(g_SlVector4_Zero));
				if ((MoveMask(CmpEq(zero, d)) & 7) != 7)
				{
					const SlVec inv = SplatX(InvLength(LengthSq3(d)));
					const Vec4 falloff = GetFalloff(SplatX(LengthSq3(d) * inv).X(), definition->m_tuning.m_range, definition->m_tuning.m_falloffExponent);
					(inv * d * SlVec(falloff) * strength * step + SlVec(*v)).Store(*v);
				}
			}
			return 0;
		}
		case SlParticleAffectorFalloff_DSqrd:
		{
			const SlVec zero = SlVec::Zero();
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				const SlVec d = SetW(SlVec(*p) - SlVec(centre), SlVec(g_SlVector4_Zero));
				if ((MoveMask(CmpEq(zero, d)) & 7) != 7)
				{
					const SlVec inv = SplatX(InvLength(LengthSq3(d)));
					(inv * inv * (inv * d) * strength * step + SlVec(*v)).Store(*v);
				}
			}
			return 0;
		}
		default:
			return 0;
		}
	case SlParticleAffectorForce_Twist:
	{
		const SlMat inverse = Inverse(SlMat(affector->m_transform));
		switch (definition->m_tuning.m_falloff)
		{
		case SlParticleAffectorFalloff_None:
		{
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				__declspec(align(16)) Vec4 local;
				TransformPoint(SlVec(*p), inverse).Store(local);
				__declspec(align(16)) Vec4 tangent;
				SlVec(-local.Y(), local.X(), 0.0f, 0.0f).Store(tangent);
				if (tangent.X() == 0.0f && tangent.Y() == 0.0f)
				{
					continue;
				}
				(Normalise3(TransformNormal(SlVec(tangent), affector->m_transform)) * strength * step + SlVec(*v)).Store(*v);
			}
			return 0;
		}
		case SlParticleAffectorFalloff_Default:
		{
			const SlVec zero = SlVec::Zero();
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				const SlVec position(*p);
				const SlVec d = SetW(position - SlVec(centre), SlVec(g_SlVector4_Zero));
				if ((MoveMask(CmpEq(zero, d)) & 7) != 7)
				{
					const Vec4 falloff = GetFalloff(SplatX(Sqrt(LengthSq3(d))).X(), definition->m_tuning.m_range, definition->m_tuning.m_falloffExponent);
					__declspec(align(16)) Vec4 local;
					TransformPoint(position, inverse).Store(local);
					const SlVec tangent = TransformNormal(SlVec(-local.Y(), local.X(), 0.0f, 0.0f), affector->m_transform);
					(Normalise3(tangent) * SlVec(falloff) * strength * step + SlVec(*v)).Store(*v);
				}
			}
			return 0;
		}
		case SlParticleAffectorFalloff_DSqrd:
		{
			const SlVec zero = SlVec::Zero();
			const Vec4* p = positions;
			for (Vec4* v = velocities; v != end; ++v, ++p)
			{
				const SlVec position(*p);
				const SlVec d = SetW(position - SlVec(centre), SlVec(g_SlVector4_Zero));
				if ((MoveMask(CmpEq(zero, d)) & 7) != 7)
				{
					const SlVec inv = SplatX(InvLength(LengthSq3(d)));
					const SlVec scale = inv * inv;
					__declspec(align(16)) Vec4 local;
					TransformPoint(position, inverse).Store(local);
					const SlVec tangent = TransformNormal(SlVec(-local.Y(), local.X(), 0.0f, 0.0f), affector->m_transform);
					(Normalise3(tangent) * scale * strength * step + SlVec(*v)).Store(*v);
				}
			}
			return 0;
		}
		default:
			return 0;
		}
	}
	default:
		return 0;
	}
}

// the collision affector's task (data: the container, the affector)
unsigned int SlParticle_AffectorTask_Collision(void* data)
{
	using namespace SlSimdMath;
	const SlParticleContainer* const container = static_cast<const AffectorTaskData*>(data)->m_pContainer;
	const SlInstanceParticleAffector* const affector = static_cast<const AffectorTaskData*>(data)->m_pAffector;
	const SlDefinitionParticleAffector_Collision* const definition = static_cast<const SlDefinitionParticleAffector_Collision*>(affector->m_pDefinition.Get());
	const SlParticleContainerBuffer& buffer = container->m_buffers[g_SlParticle_BufferIndex.Get()];
	const unsigned int count = buffer.m_count;
	if (count == 0 || buffer.m_streams[kStream_Age] == 0)
	{
		return 1;
	}
	// the original: kMinCollisionStep < step, which its 60 Hz steps only failed when the clock stood; not in the
	// original: the display frames' shorter steps look ahead only their own move (a 1/120 s look-ahead bounced a
	// particle on past its own step)
	const float step = container->m_dt;
	const float dt = 0.0f < step ? step : kMinCollisionStep;
	const SlVec dtv(dt, dt, dt, 0.0f);
	const Vec4& centre = affector->m_transform.row[3];
	Vec4* const positions = static_cast<Vec4*>(buffer.m_streams[kStream_Position]);
	Vec4* const end = positions + count;
	switch (definition->m_shape)
	{
	case SlDefinitionParticleAffector_Collision::Shape_Sphere: // a sphere of the tuning range about the centre
		switch (definition->m_response)
		{
		case SlDefinitionParticleAffector_Collision::Response_Kill: // kill the particles inside
		{
			const SlVec radius = SlVec::Splat(definition->m_tuning.m_range);
			Vec4* age = static_cast<Vec4*>(buffer.m_streams[kStream_Age]);
			for (const Vec4* p = positions; p != end; ++p, ++age)
			{
				if ((MoveMask(CmpLe(SplatX(Sqrt(LengthSq3(SlVec(*p) - SlVec(centre)))), radius)) & 7) == 7)
				{
					CopyYToX(SlVec(*age)).Store(*age);
				}
			}
			return 0;
		}
		case SlDefinitionParticleAffector_Collision::Response_Reflect: // bounce off the surface
		{
			const SlVec restitution = SlVec::Splat(affector->m_strength);
			Vec4* v = static_cast<Vec4*>(buffer.m_streams[kStream_Velocity]);
			for (Vec4* p = positions; p != end; ++p, ++v)
			{
				float t = -1.0f;
				__declspec(align(16)) Vec4 move;
				(dtv * SlVec(*v)).Store(move);
				if (!SlParticle_RaySphere(*p, centre, definition->m_tuning.m_range, move, &t) || t < -1e-06f || !(t < 1.000001f))
				{
					continue;
				}
				const SlVec position = SlVec::Splat(t) * SlVec(move) + SlVec(*p);
				position.Store(*p);
				const SlVec normal = Normalise3(SetW(position - SlVec(centre), SlVec(g_SlVector4_Zero)));
				const SlVec velocity(*v);
				const SlVec direction = Normalise3(velocity);
				const SlVec reflected = direction - Dot3Splat(direction, normal) * normal * SlVec(cTwo);
				SetW(SplatX(Sqrt(LengthSq3(velocity))) * restitution * reflected, velocity).Store(*v);
				(SlVec::Splat(1.0f - t) * SplatX(Sqrt(LengthSq3(SlVec(move)))) * reflected + SlVec(*p)).Store(*p);
			}
			return 0;
		}
		default:
			return 0;
		}
	case SlDefinitionParticleAffector_Collision::Shape_Quad: // the plane of the affector's x and y axes, optionally only a rectangle of it
		switch (definition->m_response)
		{
		case SlDefinitionParticleAffector_Collision::Response_Kill: // kill the particles behind it
		{
			SlParticlePlane plane;
			__declspec(align(16)) Vec4 p1;
			__declspec(align(16)) Vec4 p2;
			(SlVec(centre) + SlVec(affector->m_transform.row[0])).Store(p1);
			(SlVec(centre) + SlVec(affector->m_transform.row[1])).Store(p2);
			plane.FromPoints(centre, p1, p2);
			Vec4* age = static_cast<Vec4*>(buffer.m_streams[kStream_Age]);
			if (definition->m_minX < definition->m_maxX && definition->m_minY < definition->m_maxY)
			{
				const SlVec zero = SlVec::Zero();
				for (const Vec4* p = positions; p != end; ++p, ++age)
				{
					const SlVec position(*p);
					__declspec(align(16)) Vec4 point;
					SetW(position, SlVec(g_SlVector4_One)).Store(point);
					__declspec(align(16)) Vec4 distance;
					plane.Distance(point, &distance);
					const SlVec d(distance);
					if ((MoveMask(CmpLt(d, zero)) & 7) == 7)
					{
						const SlVec onPlane = position - SlVec(plane.m_plane) * d - SlVec(centre);
						__declspec(align(16)) Vec4 alongX;
						Dot3Splat(onPlane, SlVec(affector->m_transform.row[0])).Store(alongX);
						if (alongX.X() < definition->m_maxX && definition->m_minX < alongX.X())
						{
							__declspec(align(16)) Vec4 alongY;
							Dot3Splat(onPlane, SlVec(affector->m_transform.row[1])).Store(alongY);
							if (alongY.X() < definition->m_maxY && definition->m_minY < alongY.X())
							{
								CopyYToX(SlVec(*age)).Store(*age);
							}
						}
					}
				}
			}
			else
			{
				const SlVec planeVector(plane.m_plane);
				const SlVec w = SplatX(SplatW(planeVector));
				const SlVec zero = SlVec::Zero();
				for (const Vec4* p = positions; p != end; ++p, ++age)
				{
					if ((MoveMask(CmpLt(w + Dot3Splat(planeVector, SlVec(*p)), zero)) & 7) == 7)
					{
						CopyYToX(SlVec(*age)).Store(*age);
					}
				}
			}
			return 0;
		}
		case SlDefinitionParticleAffector_Collision::Response_Reflect: // bounce off it
		{
			const SlVec restitution = SlVec::Splat(affector->m_strength);
			SlParticlePlane plane;
			__declspec(align(16)) Vec4 p1;
			__declspec(align(16)) Vec4 p2;
			(SlVec(centre) + SlVec(affector->m_transform.row[0])).Store(p1);
			(SlVec(centre) + SlVec(affector->m_transform.row[1])).Store(p2);
			plane.FromPoints(centre, p1, p2);
			Vec4* v = static_cast<Vec4*>(buffer.m_streams[kStream_Velocity]);
			const bool rectangle = definition->m_minX < definition->m_maxX && definition->m_minY < definition->m_maxY;
			if (rectangle)
			{
				for (Vec4* p = positions; p != end; ++p, ++v)
				{
					float t = -1.0f;
					__declspec(align(16)) Vec4 move;
					__declspec(align(16)) Vec4 relative;
					(dtv * SlVec(*v)).Store(move);
					(SlVec(*p) - SlVec(centre)).Store(relative);
					if (plane.RayIntersect(&t, relative, move) == 0 || !(t > -1e-06f) || !(t <= 1.000001f))
					{
						continue;
					}
					const SlVec position = SlVec::Splat(t) * SlVec(move) + SlVec(*p);
					position.Store(*p);
					const SlVec onPlane = position - SlVec(centre);
					__declspec(align(16)) Vec4 alongX;
					Dot3Splat(onPlane, SlVec(affector->m_transform.row[0])).Store(alongX);
					if (!(alongX.X() < definition->m_maxX && definition->m_minX < alongX.X()))
					{
						continue;
					}
					__declspec(align(16)) Vec4 alongY;
					Dot3Splat(onPlane, SlVec(affector->m_transform.row[1])).Store(alongY);
					if (!(alongY.X() < definition->m_maxY && definition->m_minY < alongY.X()))
					{
						continue;
					}
					const float remaining = 1.0f - t;
					const SlVec normal(affector->m_transform.row[2]);
					const SlVec velocity(*v);
					const SlVec direction = Normalise3(velocity);
					const SlVec reflected = direction - Dot3Splat(direction, normal) * normal * SlVec(cTwo);
					SetW(SplatX(Sqrt(LengthSq3(velocity))) * restitution * reflected, velocity).Store(*v);
					(SlVec::Splat(remaining) * SplatX(Sqrt(LengthSq3(SlVec(move)))) * reflected + SlVec(*p)).Store(*p);
				}
			}
			else
			{
				for (Vec4* p = positions; p != end; ++p, ++v)
				{
					float t = -1.0f;
					__declspec(align(16)) Vec4 move;
					__declspec(align(16)) Vec4 relative;
					(dtv * SlVec(*v)).Store(move);
					(SlVec(*p) - SlVec(centre)).Store(relative);
					if (plane.RayIntersect(&t, relative, move) == 0 || !(t > -1e-06f) || !(t <= 1.000001f))
					{
						continue;
					}
					const float remaining = 1.0f - t;
					(SlVec::Splat(t) * SlVec(move) + SlVec(*p)).Store(*p);
					const SlVec normal(affector->m_transform.row[2]);
					const SlVec velocity(*v);
					const SlVec direction = Normalise3(velocity);
					const SlVec reflected = direction - Dot3Splat(direction, normal) * normal * SlVec(cTwo);
					SetW(SplatX(Sqrt(LengthSq3(velocity))) * restitution * reflected, velocity).Store(*v);
					(SlVec::Splat(remaining) * SplatX(Sqrt(LengthSq3(SlVec(move)))) * reflected + SlVec(*p)).Store(*p);
				}
			}
			return 0;
		}
		default:
			return 0;
		}
	default:
		return 0;
	}
}

unsigned int SlParticle_AffectorTask_Turbulance(void* data)
{
	using namespace SlSimdMath;
	const SlParticleContainer* const container = static_cast<const AffectorTaskData*>(data)->m_pContainer;
	const SlInstanceParticleAffector_Turbulance* const affector =
		static_cast<const SlInstanceParticleAffector_Turbulance*>(static_cast<const AffectorTaskData*>(data)->m_pAffector);
	const SlDefinitionParticleAffector_Turbulance* const definition = static_cast<const SlDefinitionParticleAffector_Turbulance*>(affector->m_pDefinition.Get());
	const SlParticleContainerBuffer& buffer = container->m_buffers[g_SlParticle_BufferIndex.Get()];
	const unsigned int count = buffer.m_count;
	if (count == 0 || buffer.m_streams[kStream_Age] == 0)
	{
		return 1;
	}
	const Vec4* position = static_cast<Vec4*>(buffer.m_streams[kStream_Position]);
	Vec4* const velocities = static_cast<Vec4*>(buffer.m_streams[kStream_Velocity]);
	const float dt = container->m_dt;
	const SlVec scale = SlVec::Splat(affector->m_strength) * SlVec(definition->m_magnitude) * SlVec::Splat(dt);
	const SlVec offset = SlVec(definition->m_offset) + SlVec(affector->m_velocity) + SlVec(affector->m_transform.row[3]);
	for (Vec4* velocity = velocities; velocity != velocities + count; ++velocity, ++position)
	{
		Vec4 sample;
		(offset - SlVec(*position) * SlVec(definition->m_frequency)).Store(sample);
		const float floorX = static_cast<float>(floor(sample.X()));
		const float floorY = static_cast<float>(floor(sample.Y()));
		const float floorZ = static_cast<float>(floor(sample.Z()));
		const float fx = sample.X() - floorX;
		const float fy = sample.Y() - floorY;
		const float fz = sample.Z() - floorZ;
		const int x0 = static_cast<int>(floorX);
		const int x1 = static_cast<int>(floorX + 1.0f);
		const int y0 = static_cast<int>(floorY);
		const int y1 = static_cast<int>(floorY + 1.0f);
		const int z0 = static_cast<int>(floorZ);
		const int z1 = static_cast<int>(floorZ + 1.0f);
		const int h00 = z0 + y0 + g_SlParticle_NoiseHashY[y0 & 0xFF] + g_SlParticle_NoiseHashZ[z0 & 0xFF];
		const int h10 = z0 + y1 + g_SlParticle_NoiseHashY[y1 & 0xFF] + g_SlParticle_NoiseHashZ[z0 & 0xFF];
		const int h11 = z1 + y1 + g_SlParticle_NoiseHashY[y1 & 0xFF] + g_SlParticle_NoiseHashZ[z1 & 0xFF];
		const int h01 = z1 + y0 + g_SlParticle_NoiseHashY[y0 & 0xFF] + g_SlParticle_NoiseHashZ[z1 & 0xFF];
		const unsigned int i000 = (x0 + h00) & 0xFF;
		const unsigned int i100 = (x1 + h00) & 0xFF;
		const unsigned int i010 = (x0 + h10) & 0xFF;
		const unsigned int i110 = (x1 + h10) & 0xFF;
		const unsigned int i001 = (x0 + h01) & 0xFF;
		const unsigned int i101 = (x1 + h01) & 0xFF;
		const unsigned int i011 = (x0 + h11) & 0xFF;
		const unsigned int i111 = (x1 + h11) & 0xFF;
		const SlVec l000(g_SlParticle_NoiseTable[i000], g_SlParticle_NoiseTable1[i000], g_SlParticle_NoiseTable2[i000], g_SlParticle_NoiseTable3[i000]);
		const SlVec l100(g_SlParticle_NoiseTable[i100], g_SlParticle_NoiseTable1[i100], g_SlParticle_NoiseTable2[i100], g_SlParticle_NoiseTable3[i100]);
		const SlVec l010(g_SlParticle_NoiseTable[i010], g_SlParticle_NoiseTable1[i010], g_SlParticle_NoiseTable2[i010], g_SlParticle_NoiseTable3[i010]);
		const SlVec l110(g_SlParticle_NoiseTable[i110], g_SlParticle_NoiseTable1[i110], g_SlParticle_NoiseTable2[i110], g_SlParticle_NoiseTable3[i110]);
		const SlVec l001(g_SlParticle_NoiseTable[i001], g_SlParticle_NoiseTable1[i001], g_SlParticle_NoiseTable2[i001], g_SlParticle_NoiseTable3[i001]);
		const SlVec l101(g_SlParticle_NoiseTable[i101], g_SlParticle_NoiseTable1[i101], g_SlParticle_NoiseTable2[i101], g_SlParticle_NoiseTable3[i101]);
		const SlVec l011(g_SlParticle_NoiseTable[i011], g_SlParticle_NoiseTable1[i011], g_SlParticle_NoiseTable2[i011], g_SlParticle_NoiseTable3[i011]);
		const SlVec l111(g_SlParticle_NoiseTable[i111], g_SlParticle_NoiseTable1[i111], g_SlParticle_NoiseTable2[i111], g_SlParticle_NoiseTable3[i111]);
		const SlVec front = Lerp(Lerp(l000, l100, fx), Lerp(l010, l110, fx), fy);
		const SlVec back = Lerp(Lerp(l001, l101, fx), Lerp(l011, l111, fx), fy);
		(Lerp(front, back, fz) * scale + SlVec(*velocity)).Store(*velocity);
	}
	return 0;
}
