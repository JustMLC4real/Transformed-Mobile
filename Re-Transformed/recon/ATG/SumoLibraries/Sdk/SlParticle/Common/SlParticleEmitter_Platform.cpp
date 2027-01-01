#include "SlParticleEmitter_Platform.h"
#include "SlMemory/Common/SlMemory.h"
#include "SlParticleEmitter.h"
#include "SlParticleContainer.h"
#include "SlParticleStyle.h"
#include "SlParticleStyleTypes.h"
#include "SlParticleUtils.h"
#include "SlMaths/Common/SlMatrix4.h"
#include "SlMaths/Common/SlSimd.h"
#include "SlParticle_Platform.h"
#include "SlMaths/Common/SlMathsConstants.h"
#include "SlParticle.h"
#include "SlParticleEmitterParams.h"
#include <math.h>
#include <stdlib.h>
#include "SlCore/PcDx9/SlClock.h"

__declspec(align(16)) const float SlParticleTable::ms_RandomTableF32[512] =
{
#include "program_tables/g_SlParticle_RandomFloats.inc"
}; // 0x009F0300
unsigned int hsv_table[256] =
{
#include "program_tables/g_SlParticle_ColourPalette.inc"
};  // 0x00B154F0

namespace
{
	typedef SlSimdMath::SlVector4 Vec4;
	typedef SlParticleEmitterSpawnParams SpawnParams;

	// Guessed: the names.
	enum
	{
		kDefFlag_VelocityOut = 0x1,
		kDefFlag_AlongPath = 0x2,
		kDefFlag_Inherit = 0x4,
		kDefFlag_RandomDirection = 0x8
	};

	const unsigned int kDoneFill = 0xCACACACA;

	// a hue, saturation and brightness (and alpha) turned to a colour from the palette, in place.
	// The name is a guess
	void PaletteColour(float* hsv)
	{
		const unsigned int rgb = hsv_table[static_cast<int>(hsv[0] * 256.0f) & 0xFF];
		const float saturation = hsv[1];
		const float brightness = hsv[2];
		const float grey = 1.0f - saturation;
		const float blue = (static_cast<float>((rgb >> 16) & 0xFF) / 255.0f * saturation + grey) * brightness;
		hsv[0] = (static_cast<float>(rgb & 0xFF) / 255.0f * saturation + grey) * brightness;
		hsv[1] = brightness * (static_cast<float>((rgb >> 8) & 0xFF) / 255.0f * saturation + grey);
		hsv[2] = blue;
	}
}

unsigned int SLP::EmitterSpawn_Basic_ThreadFunc_Platform(void* data)
{
	using namespace SlSimdMath;
	SlParticleSpawnTaskData& task = *static_cast<SlParticleSpawnTaskData*>(data);
	const SlParticleSpawnEvent& event = *task.m_pEvent;
	unsigned int random = task.m_random;
	const SlInstanceParticleEmitter* const emitter = event.m_pEmitter;
	const SlDefinitionParticleEmitter* const definition = emitter->m_pDefinition;
	SlParticleContainer* const eventContainer = event.m_pContainer;
	if (definition == 0)
	{
		task.m_pEvent = reinterpret_cast<SlParticleSpawnEvent*>(static_cast<size_t>(kDoneFill));
		task.m_random = kDoneFill;
		return 0;
	}
	if (emitter->m_pSystem == 0)
	{
		return 0;
	}
	if (event.m_granted == 0 || eventContainer == 0)
	{
		task.m_pEvent = reinterpret_cast<SlParticleSpawnEvent*>(static_cast<size_t>(kDoneFill));
		task.m_random = kDoneFill;
		return 0;
	}
	const SlParticleStyle* const style = definition->m_pStyle;
	const SpawnParams& spawn = definition->m_spawnParams;
	SlParticleContainer* container = emitter->m_pStyle;
	if (container == 0)
	{
		if (eventContainer->m_pStyle != definition->m_pStyle)
		{
			task.m_pEvent = reinterpret_cast<SlParticleSpawnEvent*>(static_cast<size_t>(kDoneFill));
			task.m_random = kDoneFill;
			return 1;
		}
		container = eventContainer;
	}
	SlParticleContainerBuffer& buffer = container->m_buffers[SlParticle::ms_ContainerWriteBuffer.Get()];
	if (buffer.m_streams[kStream_Age] == 0)
	{
		task.m_pEvent = reinterpret_cast<SlParticleSpawnEvent*>(static_cast<size_t>(kDoneFill));
		task.m_random = kDoneFill;
		return 1;
	}
	const SlMatrix4& world = event.m_world;

	for (Vec4* age = buffer.m_streams[kStream_Age] + event.m_first, *end = age + event.m_granted; age != end; ++age)
	{
		const float a = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
		const float b = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
		random += 2;
		const float life = (style->m_lifetimeRandom * a + style->m_lifetime) * emitter->m_fLifeMul;
		const float born = static_cast<float>(SlClock::ms_uiLogicTicks);
		SlVec(0.0f, life, born, b * 256.0f).Store(*age);
	}

	if (style->m_lockScaleAxes)
	{
		for (Vec4* size = buffer.m_streams[kStream_Size] + event.m_first, *end = size + event.m_granted; size != end; ++size)
		{
			(SlVec::Splat(SlParticleTable::ms_RandomTableF32[random & 0x1FF]) * style->m_scaleRandom + style->m_scale).Store(*size);
			(SlVec(*size) * SlVec(emitter->m_scaleMul)).Store(*size);
			++random;
		}
	}
	else
	{
		for (Vec4* size = buffer.m_streams[kStream_Size] + event.m_first, *end = size + event.m_granted; size != end; ++size)
		{
			const float a = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
			const float b = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
			random += 2;
			(SlVec(a, b, 0.0f, 0.0f) * style->m_scaleRandom + style->m_scale).Store(*size);
			(SlVec(*size) * SlVec(emitter->m_scaleMul)).Store(*size);
		}
	}
	for (Vec4* scale = buffer.m_streams[kStream_Scale] + event.m_first, *end = scale + event.m_granted; scale != end; ++scale)
	{
		SlVec(1.0f, 1.0f, 1.0f, 1.0f).Store(*scale);
	}

	// the position (and the velocity out of the shape) by the shape, in the event's transform
	switch (spawn.m_shape)
	{
	case SlParticleEmitterSpawnParams::Shape_Default: // a box
		if ((spawn.m_flags & kDefFlag_VelocityOut) != 0)
		{
			Vec4* velocity = buffer.m_streams[kStream_Velocity] + event.m_first;
			for (Vec4* position = buffer.m_streams[kStream_Position] + event.m_first, *end = position + event.m_granted; position != end; ++position, ++velocity)
			{
				const float w = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
				const float x = static_cast<float>(rand() % 4096) * 0.00024414062f;
				const float y = static_cast<float>(rand() % 4096) * 0.00024414062f;
				const float z = static_cast<float>(rand() % 4096) * 0.00024414062f;
				const float s = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
				const float spin = SlParticleTable::ms_RandomTableF32[(random + 2) & 0x1FF];
				random += 3;
				const SlVec local = SlVec(x, y, z, w) * spawn.m_positionAngleRandom + spawn.m_positionAngle;
				const SlVec speed = SlVec(s, s, s, spin) * spawn.m_velocitySpinRandom + spawn.m_velocitySpin;
				local.Store(*velocity);
				const SlVec direction = Normalise3(local);
				direction.Store(*velocity);
				const SlVec v = SetW(direction, SlVec(cOne)) * speed;
				v.Store(*velocity);
				const SlVec turned = SetW(TransformNormal(v, world), speed);
				turned.Store(*velocity);
				(turned * emitter->m_velocityMul).Store(*velocity);
				SetW(TransformPoint(local, world), local).Store(*position);
			}
		}
		else
		{
			for (Vec4* position = buffer.m_streams[kStream_Position] + event.m_first, *end = position + event.m_granted; position != end; ++position)
			{
				const float w = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
				++random;
				const float x = static_cast<float>(rand() % 4096) * 0.00024414062f;
				const float y = static_cast<float>(rand() % 4096) * 0.00024414062f;
				const float z = static_cast<float>(rand() % 4096) * 0.00024414062f;
				const SlVec local = SlVec(x, y, z, w) * spawn.m_positionAngleRandom + spawn.m_positionAngle;
				SetW(TransformPoint(local, world), local).Store(*position);
			}
		}
		break;
	case SlParticleEmitterSpawnParams::Shape_Eliptical: // a sphere (or the part of it the angle ranges allow), from the inner radius fraction out
	{
		const bool partial = spawn.m_radialSize < 1.0f || spawn.m_polarSize < 1.0f;
		if ((spawn.m_flags & kDefFlag_VelocityOut) != 0)
		{
			Vec4* velocity = buffer.m_streams[kStream_Velocity] + event.m_first;
			for (Vec4* position = buffer.m_streams[kStream_Position] + event.m_first, *end = position + event.m_granted; position != end; ++position, ++velocity)
			{
				SlVec direction;
				if (!partial)
				{
					const float x = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
					const float y = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
					const float z = SlParticleTable::ms_RandomTableF32[(random + 2) & 0x1FF];
					random += 3;
					direction = Normalise3(SlVec(x, y, z, 0.5f) * SlVec(2.0f, 2.0f, 2.0f, 2.0f) + SlVec(-1.0f, -1.0f, -1.0f, -1.0f));
				}
				else
				{
					const float a = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
					const float b = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
					random += 2;
					const float theta = (spawn.m_radialSize * a + spawn.m_radialStart) * kTwoPi;
					const float phi = (spawn.m_polarSize * b + spawn.m_polarStart) * kPi;
					const float sinPhi = sinf(phi);
					const float x = sinf(theta) * sinPhi;
					const float y = cosf(phi);
					const float z = cosf(theta) * sinPhi;
					direction = SlVec(x, y, z, 0.0f);
				}
				const SlVec n = Normalise3(direction);
				const float inner = spawn.m_radiusA;
				const float radius = (1.0f - inner) * SlParticleTable::ms_RandomTableF32[random & 0x1FF] + inner;
				const float w = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
				const float s = SlParticleTable::ms_RandomTableF32[(random + 2) & 0x1FF];
				const float spin = SlParticleTable::ms_RandomTableF32[(random + 3) & 0x1FF];
				random += 4;
				const SlVec local = SetW(n * SlVec::Splat(radius) * SlVec(0.5f, 0.5f, 0.5f, 0.5f) + SlVec(0.5f, 0.5f, 0.5f, 0.5f), SlVec::Splat(w))
					* spawn.m_positionAngleRandom + spawn.m_positionAngle;
				const SlVec speed = SlVec(s, s, s, spin) * spawn.m_velocitySpinRandom + spawn.m_velocitySpin;
				local.Store(*velocity);
				const SlVec v = Normalise3(local) * speed;
				v.Store(*velocity);
				const SlVec turned = SetW(TransformNormal(v, world), speed);
				turned.Store(*velocity);
				(turned * emitter->m_velocityMul).Store(*velocity);
				SetW(TransformPoint(local, world), local).Store(*position);
			}
		}
		else
		{
			for (Vec4* position = buffer.m_streams[kStream_Position] + event.m_first, *end = position + event.m_granted; position != end; ++position)
			{
				SlVec direction;
				if (!partial)
				{
					const float x = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
					const float y = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
					const float z = SlParticleTable::ms_RandomTableF32[(random + 2) & 0x1FF];
					random += 3;
					direction = Normalise3(SlVec(x, y, z, 0.5f) * SlVec(2.0f, 2.0f, 2.0f, 2.0f) + SlVec(-1.0f, -1.0f, -1.0f, -1.0f));
				}
				else
				{
					const float a = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
					const float b = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
					random += 2;
					const float theta = (spawn.m_radialSize * a + spawn.m_radialStart) * kTwoPi;
					const float phi = (spawn.m_polarSize * b + spawn.m_polarStart) * kPi;
					const float sinPhi = sinf(phi);
					const float x = sinf(theta) * sinPhi;
					const float y = cosf(phi);
					const float z = cosf(theta) * sinPhi;
					direction = SlVec(x, y, z, 0.0f);
				}
				const float inner = spawn.m_radiusA;
				const float radius = (1.0f - inner) * SlParticleTable::ms_RandomTableF32[random & 0x1FF] + inner;
				const float w = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
				random += 2;
				const SlVec local = SetW(SlVec::Splat(radius) * direction * SlVec(0.5f, 0.5f, 0.5f, 0.5f) + SlVec(0.5f, 0.5f, 0.5f, 0.5f), SlVec::Splat(w))
					* spawn.m_positionAngleRandom + spawn.m_positionAngle;
				SetW(TransformPoint(local, world), local).Store(*position);
			}
		}
		break;
	}
	case SlParticleEmitterSpawnParams::Shape_BoxFrameXY: // the edge of a square: one axis at 0 or 1, the other along it
		if ((spawn.m_flags & kDefFlag_VelocityOut) == 0)
		{
			for (Vec4* position = buffer.m_streams[kStream_Position] + event.m_first, *end = position + event.m_granted; position != end; ++position)
			{
				const float a = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
				const float b = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
				const float side = (SlParticleTable::ms_RandomTableInt[(random + 2) & 0x1FF] & 1) != 0 ? 1.0f : 0.0f;
				const float w = SlParticleTable::ms_RandomTableF32[(random + 3) & 0x1FF];
				random += 4;
				float u = a;
				float v = side;
				if (fabsf(b) < fabsf(a))
				{
					u = side;
					v = b;
				}
				const SlVec local = SlVec(u, v, 0.0f, w) * spawn.m_positionAngleRandom + spawn.m_positionAngle;
				SetW(TransformPoint(local, world), local).Store(*position);
			}
		}
		else
		{
			Vec4* velocity = buffer.m_streams[kStream_Velocity] + event.m_first;
			for (Vec4* position = buffer.m_streams[kStream_Position] + event.m_first, *end = position + event.m_granted; position != end; ++position, ++velocity)
			{
				const float a = SlParticleTable::ms_RandomTableF32[random & 0x1FF];
				const float b = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF];
				const float side = (SlParticleTable::ms_RandomTableInt[(random + 2) & 0x1FF] & 1) != 0 ? 1.0f : 0.0f;
				const float w = SlParticleTable::ms_RandomTableF32[(random + 3) & 0x1FF];
				float u = a;
				float v = side;
				if (fabsf(b) < fabsf(a))
				{
					u = side;
					v = b;
				}
				const SlVec local = SlVec(u, v, 0.0f, w) * spawn.m_positionAngleRandom + spawn.m_positionAngle;
				const float s = SlParticleTable::ms_RandomTableF32[(random + 4) & 0x1FF];
				const float spin = SlParticleTable::ms_RandomTableF32[(random + 5) & 0x1FF];
				random += 6;
				const SlVec speed = SlVec(s, s, s, spin) * spawn.m_velocitySpinRandom + spawn.m_velocitySpin;
				local.Store(*velocity);
				const SlVec direction = Normalise3(local);
				direction.Store(*velocity);
				const SlVec out = SetW(direction, SlVec(cOne)) * speed;
				out.Store(*velocity);
				const SlVec turned = SetW(TransformNormal(out, world), speed);
				turned.Store(*velocity);
				(turned * emitter->m_velocityMul).Store(*velocity);
				SetW(TransformPoint(local, world), local).Store(*position);
			}
		}
		break;
	default:
		break;
	}

	// the velocity when it does not come from the shape: a random vector, or a random direction
	if ((spawn.m_flags & kDefFlag_VelocityOut) == 0)
	{
		if ((spawn.m_flags & kDefFlag_RandomDirection) == 0)
		{
			for (Vec4* velocity = buffer.m_streams[kStream_Velocity] + event.m_first, *end = velocity + event.m_granted; velocity != end; ++velocity)
			{
				const SlVec v = SlVec(&SlParticleTable::ms_RandomTableF32[(random * 4) & 0x7F]) * spawn.m_velocitySpinRandom + spawn.m_velocitySpin;
				++random;
				const SlVec turned = SetW(TransformNormal(v, world), v);
				turned.Store(*velocity);
				(turned * emitter->m_velocityMul).Store(*velocity);
			}
		}
		else
		{
			for (Vec4* velocity = buffer.m_streams[kStream_Velocity] + event.m_first, *end = velocity + event.m_granted; velocity != end; ++velocity)
			{
				const float theta = SlParticleTable::ms_RandomTableF32[random & 0x1FF] * kTwoPi;
				const float phi = SlParticleTable::ms_RandomTableF32[(random + 1) & 0x1FF] * kPi;
				const float sinPhi = sinf(phi);
				const SlVec direction = SlVec(sinf(theta), cosf(phi), cosf(theta), 0.0f) * SlVec(sinPhi, 1.0f, sinPhi, 0.0f);
				const float spin = SlParticleTable::ms_RandomTableF32[(random + 2) & 0x1FF];
				random += 3;
				const SlVec v = SetW(direction * SlVec(0.5f, 0.5f, 0.5f, 0.5f) + SlVec(0.5f, 0.5f, 0.5f, 0.5f), SlVec::Splat(spin))
					* spawn.m_velocitySpinRandom + spawn.m_velocitySpin;
				const SlVec turned = SetW(TransformNormal(v, world), v);
				turned.Store(*velocity);
				(turned * emitter->m_velocityMul).Store(*velocity);
			}
		}
	}

	// the emitter's own velocity (its move this frame over the frame time)
	if ((spawn.m_flags & kDefFlag_Inherit) != 0)
	{
		const SlVec move = SetW(SlVec(world.row[3]) - event.m_previousPosition, SlVec(cZero)) / SlVec::Splat(event.m_dt)
			* SlVec::Splat(spawn.m_emitterVelocityMul);
		for (Vec4* velocity = buffer.m_streams[kStream_Velocity] + event.m_first, *end = velocity + event.m_granted; velocity != end; ++velocity)
		{
			(SlVec(*velocity) + move).Store(*velocity);
		}
	}

	// spread along the emitter's path this frame: back towards the previous position and older
	if ((spawn.m_flags & kDefFlag_AlongPath) != 0)
	{
		const float n = static_cast<float>(event.m_granted);
		const float step = 1.0f / n;
		const float ageStep = event.m_dt / n;
		Vec4* const ages = buffer.m_streams[kStream_Age] + event.m_first;
		Vec4* const positions = buffer.m_streams[kStream_Position] + event.m_first;
		Vec4* const velocities = buffer.m_streams[kStream_Velocity] + event.m_first;
		const SlVec back = (SlVec(event.m_previousPosition) - SlVec(world.row[3])) * SlVec::Splat(step);
		const SlVec older(ageStep, 0.0f, 0.0f, 0.0f);
		for (unsigned int i = 1; i < event.m_granted; ++i)
		{
			const SlVec k = SlVec::Splat(static_cast<float>(i));
			(k * back + SlVec(positions[i])).Store(positions[i]);
			(k * older + ages[i]).Store(ages[i]);
			(SplatX(SlVec(ages[i])) * velocities[i] + SlVec(positions[i])).Store(positions[i]);
		}
	}

	if (!style->m_asHsv)
	{
		if (style->m_lockColourChannels)
		{
			for (Vec4* colour = buffer.m_streams[kStream_Colour] + event.m_first, *end = colour + event.m_granted; colour != end; ++colour)
			{
				const SlVec c = SlVec::Splat(SlParticleTable::ms_RandomTableF32[random & 0x1FF]) * style->m_colourRandom + style->m_colour;
				c.Store(*colour);
				(SlVec(emitter->m_colourMul) * c).Store(*colour);
				++random;
			}
		}
		else
		{
			for (Vec4* colour = buffer.m_streams[kStream_Colour] + event.m_first, *end = colour + event.m_granted; colour != end; ++colour)
			{
				const SlVec c = SlVec(&SlParticleTable::ms_RandomTableF32[(random * 4) & 0x7F]) * style->m_colourRandom + style->m_colour;
				c.Store(*colour);
				(SlVec(emitter->m_colourMul) * c).Store(*colour);
				++random;
			}
		}
	}
	else
	{
		if (style->m_lockColourChannels)
		{
			for (Vec4* colour = buffer.m_streams[kStream_Colour] + event.m_first, *end = colour + event.m_granted; colour != end; ++colour)
			{
				__declspec(align(16)) float hsv[4];
				(SlVec::Splat(SlParticleTable::ms_RandomTableF32[random & 0x1FF]) * style->m_colourRandom + style->m_colour).Store(hsv);
				++random;
				PaletteColour(hsv);
				const SlVec c = SlVec::LoadUnaligned(hsv);
				c.Store(*colour);
				(c * SlVec(emitter->m_colourMul)).Store(*colour);
			}
		}
		else
		{
			for (Vec4* colour = buffer.m_streams[kStream_Colour] + event.m_first, *end = colour + event.m_granted; colour != end; ++colour)
			{
				__declspec(align(16)) float hsv[4];
				(SlVec(&SlParticleTable::ms_RandomTableF32[(random * 4) & 0x7F]) * style->m_colourRandom + style->m_colour).Store(hsv);
				++random;
				PaletteColour(hsv);
				const SlVec c = SlVec::LoadUnaligned(hsv);
				c.Store(*colour);
				(c * SlVec(emitter->m_colourMul)).Store(*colour);
			}
		}
	}
	for (Vec4* colourScale = buffer.m_streams[kStream_ColourScale] + event.m_first, *end = colourScale + event.m_granted; colourScale != end; ++colourScale)
	{
		SlVec(1.0f, 1.0f, 1.0f, 1.0f).Store(*colourScale);
	}

	const SlParticleStyleParams& params = style->m_params;
	switch (params.m_uvMode)
	{
	case SlParticleUVMode_Static:
		for (Vec4* rect = buffer.m_streams[kStream_TexRect] + event.m_first, *end = rect + event.m_granted; rect != end; ++rect)
		{
			*rect = params.m_uvTilesRect;
		}
		break;
	case SlParticleUVMode_Random:
	case SlParticleUVMode_PerFrameRandom:
	{
		const unsigned int frames = params.m_numTilesY * params.m_numTilesX;
		if (frames != 0)
		{
			if (frames > 1)
			{
				const float width = 1.0f / params.m_numTilesX;
				const float height = 1.0f / params.m_numTilesY;
				const SlVec cell(width, height, width, height);
				const Vec4& tiles = params.m_uvTilesRect;
				const SlVec origin(tiles.X(), tiles.Y(), 0.0f, 0.0f);
				const SlVec extent(tiles.Z(), tiles.W(), tiles.Z(), tiles.W());
				for (Vec4* rect = buffer.m_streams[kStream_TexRect] + event.m_first, *end = rect + event.m_granted; rect != end; ++rect)
				{
					const unsigned int frame = SlParticleTable::ms_RandomTableInt[random & 0x1FF] % frames;
					++random;
					const unsigned int column = frame % params.m_numTilesX;
					const unsigned int row = frame / params.m_numTilesX;
					(SlVec(static_cast<float>(column), static_cast<float>(row), 1.0f, 1.0f) * cell * extent + origin).Store(*rect);
				}
			}
			else
			{
				for (Vec4* rect = buffer.m_streams[kStream_TexRect] + event.m_first, *end = rect + event.m_granted; rect != end; ++rect)
				{
					*rect = params.m_uvTilesRect;
				}
			}
		}
		break;
	}
	case SlParticleUVMode_Lifetime:
	case SlParticleUVMode_Bounce:
		if (params.m_numTilesY * params.m_numTilesX != 0)
		{
			const Vec4& tiles = params.m_uvTilesRect;
			const SlVec first(tiles.X(), tiles.Y(), tiles.Z() / params.m_numTilesX, tiles.W() / params.m_numTilesY);
			for (Vec4* rect = buffer.m_streams[kStream_TexRect] + event.m_first, *end = rect + event.m_granted; rect != end; ++rect)
			{
				first.Store(*rect);
			}
		}
		break;
	default:
		break;
	}
	// the texture offset
	if (spawn.m_offsetU != 0.0f || spawn.m_offsetV != 0.0f || emitter->m_fOffsetU != 0.0f || emitter->m_fOffsetV != 0.0f)
	{
		const SlVec offset(emitter->m_fOffsetU + spawn.m_offsetU, spawn.m_offsetV + emitter->m_fOffsetV, 0.0f, 0.0f);
		for (Vec4* rect = buffer.m_streams[kStream_TexRect] + event.m_first, *end = rect + event.m_granted; rect != end; ++rect)
		{
			(offset + SlVec(*rect)).Store(*rect);
		}
	}

	// the fades' starting values (the full fades when the particles are spread along the path)
	if ((spawn.m_flags & kDefFlag_AlongPath) == 0)
	{
		const int alphaMode = params.m_alphaMode;
		if (alphaMode == SlParticleFadeMode_LinearIn || alphaMode == SlParticleFadeMode_SCurveIn || alphaMode == SlParticleFadeMode_WaveInOut)
		{
			for (Vec4* colourScale = buffer.m_streams[kStream_ColourScale] + event.m_first, *end = colourScale + event.m_granted; colourScale != end; ++colourScale)
			{
				(SlVec(1.0f, 1.0f, 1.0f, params.m_alphaFadeValA) * SlVec(*colourScale)).Store(*colourScale);
			}
		}
		else if (alphaMode == SlParticleFadeMode_LinearOut || alphaMode == SlParticleFadeMode_SCurveOut || alphaMode == SlParticleFadeMode_WaveOutIn)
		{
			for (Vec4* colourScale = buffer.m_streams[kStream_ColourScale] + event.m_first, *end = colourScale + event.m_granted; colourScale != end; ++colourScale)
			{
				(SlVec(1.0f, 1.0f, 1.0f, params.m_alphaFadeValB) * SlVec(*colourScale)).Store(*colourScale);
			}
		}
		else if (alphaMode == SlParticleFadeMode_ZeroABZero)
		{
			for (Vec4* colourScale = buffer.m_streams[kStream_ColourScale] + event.m_first, *end = colourScale + event.m_granted; colourScale != end; ++colourScale)
			{
				SetW(SlVec(*colourScale), SlVec(cZero)).Store(*colourScale);
			}
		}
		const int scaleMode = params.m_scaleMode;
		Vec4* const scales = buffer.m_streams[kStream_Scale] + event.m_first;
		Vec4* const scalesEnd = scales + event.m_granted;
		if (scaleMode == SlParticleFadeMode_LinearIn || scaleMode == SlParticleFadeMode_SCurveIn || scaleMode == SlParticleFadeMode_WaveInOut)
		{
			for (Vec4* scale = scales; scale != scalesEnd; ++scale)
			{
				(SlVec::Splat(params.m_scaleFadeValA) * *scale).Store(*scale);
			}
		}
		else if (scaleMode == SlParticleFadeMode_LinearOut || scaleMode == SlParticleFadeMode_SCurveOut || scaleMode == SlParticleFadeMode_WaveOutIn)
		{
			for (Vec4* scale = scales; scale != scalesEnd; ++scale)
			{
				(SlVec::Splat(params.m_scaleFadeValB) * *scale).Store(*scale);
			}
		}
		else if (scaleMode == SlParticleFadeMode_ZeroABZero)
		{
			for (Vec4* scale = scales; scale != scalesEnd; ++scale)
			{
				SlVec::Zero().Store(*scale);
			}
		}
	}
	else
	{
		SLP::PerformScaleAndAlphaFade(*style, buffer, event.m_first, event.m_granted);
	}
	SLP::PerformScaleAndAlphaNoise(*style, buffer, event.m_first, event.m_granted);
	SLP::PerformScaleAndAlphaRamps(*style, buffer, event.m_first, event.m_granted);
	task.m_pEvent = reinterpret_cast<SlParticleSpawnEvent*>(static_cast<size_t>(kDoneFill));
	task.m_random = kDoneFill;
	return 0;
}
