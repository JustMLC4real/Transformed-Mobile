// The classes are laid out in SlParticle/Common/SlParticleAffectorClasses.h. A definition's instance
// works out its strength each update: the definition's, or noisy from the shared noise table
// as its time runs.
#include "SlMemory/Common/SlMemory.h"
#include "SePointerArray.h"
#include "SlParticleAffectorClasses.h"
#include "SlParticleSystem.h"
#include "SlMaths/Common/SlSimd.h"
#include "SlParticleAllocator.h"
#include "SlParticle.h"
#include <math.h>
#include <new>
#include <xmmintrin.h>

namespace
{
	const unsigned int kContainerReserve = 16;
}

const float SlNoise::m_Values[256] =
{
#include "program_tables/g_SlParticle_NoiseTable.inc"
}; // 0x009F4608

SlDefinitionParticleAffector_Collision::SlDefinitionParticleAffector_Collision()
{
	m_shape = Shape_Sphere;
	m_response = Response_Kill;
	m_minX = 0.0f;
	m_minY = 0.0f;
	m_maxX = 0.0f;
	m_maxY = 0.0f;
	m_type = kType_Collision;
	m_pad98 = kFill;
	m_pad9C = kFill;
}

SlDefinitionParticleAffector::SlDefinitionParticleAffector()
	: m_type(kType_None)
{
	SlSimdMath::SlMat::Identity().Store(m_transform);
	m_tuning.m_pad1C = 0;
	m_tuning.m_strength = 1.0f;
	m_tuning.m_noiseSpeed = 1.0f;
	m_tuning.m_falloff = SlParticleAffectorFalloff_None;
	m_styleBit = 0;
	m_tuning.m_noiseAmplitude = 0.0f;
	m_tuning.m_falloffExponent = 1.0f;
	m_tuning.m_range = 1.0f;
	m_tuning.m_unknown18 = 1.0f;
	m_pSystem = 0;
}

SlDefinitionParticleAffector_Basic::SlDefinitionParticleAffector_Basic()
{
	m_type = kType_Basic;
	m_kind = SlParticleAffectorForce_Gravity;
	m_pad84 = kFill;
	m_pad88 = kFill;
	m_pad8C = kFill;
}

SlDefinitionParticleAffector_Turbulance::SlDefinitionParticleAffector_Turbulance()
{
	m_type = kType_Turbulance;
	const __m128 one = _mm_set1_ps(1.0f);
	SlSimdMath::SlVec(one).Store(m_magnitude);
	SlSimdMath::SlVec(one).Store(m_speed);
	SlSimdMath::SlVec(one).Store(m_frequency);
}

// the strength this frame: the definition's, or with noise from the shared table as the time runs
void SlInstanceParticleAffector::Update(float dt)
{
	if (m_enabled == 0)
	{
		return;
	}
	const SlDefinitionParticleAffector* const definition = m_pDefinition;
	const SlParticleAffectorTuning& tuning = definition->m_tuning;
	if (tuning.m_noiseAmplitude == 0.0f)
	{
		m_strength = tuning.m_strength * m_scale;
		return;
	}
	const float time = tuning.m_noiseSpeed * dt + m_time;
	m_time = time;
	const unsigned int index = static_cast<unsigned int>(static_cast<int>(time));
	const float fraction = time - static_cast<float>(floor(time));
	const float noise = fraction * SlNoise::m_Values[(index + 1) & 0xFF] + (1.0f - fraction) * SlNoise::m_Values[index & 0xFF];
	const float wave = noise * 0.5f + 0.5f;
	m_strength = (wave * tuning.m_noiseAmplitude + tuning.m_strength) * m_scale;
}

// the strength, then the velocity of the noise offset moved on by the definition's speed
void SlInstanceParticleAffector_Turbulance::Update(float dt)
{
	SlInstanceParticleAffector::Update(dt);
	const SlDefinitionParticleAffector_Turbulance* const definition = static_cast<const SlDefinitionParticleAffector_Turbulance*>(m_pDefinition.Get());
	const __m128 velocity = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(dt), SlSimdMath::SlVec(definition->m_speed).m), SlSimdMath::SlVec(m_velocity).m);
	SlSimdMath::SlVec(velocity).Store(m_velocity);
}

// the system's affector list without this one (the last takes its place)
void SlInstanceParticleSystem::RemoveAffector(SlInstanceParticleAffector* affector)
{
	void** item = m_affectors.m_ppData;
	if (item == 0)
	{
		return;
	}
	void** const end = item + m_affectors.m_uCount;
	int index = 0;
	if (item == end)
	{
		return;
	}
	while (*item != affector)
	{
		++item;
		++index;
		if (item == end)
		{
			return;
		}
	}
	if (index != -1)
	{
		m_affectors.m_ppData[index] = m_affectors.m_ppData[m_affectors.m_uCount - 1];
		--m_affectors.m_uCount;
	}
}

SlInstanceParticleAffector::SlInstanceParticleAffector()
	: m_enabled(1), m_time(0.0f), m_scale(1.0f), m_strength(0.0f)
{
	SlSimdMath::SlMat::Identity().Store(m_transform);
}

void SlInstanceParticleAffector::Trigger()
{
	m_enabled = 1;
	ResetVars();
}

void SlInstanceParticleAffector::ResetVars()
{
	m_time = 0.0f;
}

void SlInstanceParticleAffector::RemoveFromOwnerSystem()
{
	SlInstanceParticleSystem* const system = m_pSystem;
	if (system != 0)
	{
		system->RemoveAffector(this);
		m_pSystem = 0;
	}
}

void SlInstanceParticleAffector::Shutdown()
{
	RemoveFromOwnerSystem();
}

void SlInstanceParticleAffector_Turbulance::ResetVars()
{
	m_time = 0.0f;
	SlSimdMath::SlVec(_mm_load_ps(&static_cast<const SlDefinitionParticleAffector_Turbulance*>(m_pDefinition.Get())->m_offset.X())).Store(m_velocity);
}

// the definition's transform, room for 16 containers, and a place in the system's affectors
void SlInstanceParticleAffector::Init(SlDefinitionParticleAffector* definition, SlInstanceParticleSystem* system)
{
	if (definition == 0 || system == 0)
	{
		return;
	}
	m_pDefinition = definition;
	SlSimdMath::CopyMatrix(m_transform, definition->m_transform);
	m_containers.Reserve(kContainerReserve);
	m_containers.m_uGrowBy = kContainerReserve;
	if (m_pSystem == 0)
	{
		system->m_affectors.Add(this);
		m_pSystem = system;
	}
}

// the instances made for a system
SlInstanceParticleAffector* SlDefinitionParticleAffector_Basic::Instance(SlInstanceParticleSystem* system)
{
	void* const memory = g_SlParticleAllocator.m_pAllocLow(sizeof(SlInstanceParticleAffector_Basic), 16);
	if (memory == 0)
	{
		return 0;
	}
	SlInstanceParticleAffector* const affector = new (memory) SlInstanceParticleAffector_Basic();
	affector->Init(this, system);
	return affector;
}

SlInstanceParticleAffector* SlDefinitionParticleAffector_Collision::Instance(SlInstanceParticleSystem* system)
{
	void* const memory = g_SlParticleAllocator.m_pAllocLow(sizeof(SlInstanceParticleAffector_Collision), 16);
	if (memory == 0)
	{
		return 0;
	}
	SlInstanceParticleAffector* const affector = new (memory) SlInstanceParticleAffector_Collision();
	affector->Init(this, system);
	return affector;
}

SlInstanceParticleAffector* SlDefinitionParticleAffector_Turbulance::Instance(SlInstanceParticleSystem* system)
{
	void* const memory = g_SlParticleAllocator.m_pAllocLow(sizeof(SlInstanceParticleAffector_Turbulance), 16);
	if (memory == 0)
	{
		return 0;
	}
	SlInstanceParticleAffector* const affector = new (memory) SlInstanceParticleAffector_Turbulance();
	affector->Init(this, system);
	return affector;
}
