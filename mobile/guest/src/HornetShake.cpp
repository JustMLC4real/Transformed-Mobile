// The Hornet of the arcade game Daytona USA is never still while it drives: its body rocks over the middle between the axles,
// which shows most at the bumper, and the faster it goes the quicker. The wheels stay on the road. The wave and how quickly it
// goes by are those of the arcade game (revision A), and it goes as far as there with a damaged car: twice as far as with a whole
// one. AGES's car is shorter for its width, and so the same angle shows less at its bumper than it does there.
//
// Only when the start screen asked for it (SART_HORNETSHAKE=1).
#include "HornetShake.h"
#include "Libraries/Race/Source/GameConfig.h"
#include "Libraries/Race/Source/GenHashTable_GameHashes.h"
#include "SlMaths/Common/SlMathsConstants.h"
#include "SlMaths/Common/SlQuaternionSimd.h"
#include "SlMaths/Common/SlSimd.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace
{
	const int kPlaces = 32;
	// How far a whole car is turned at each place of the wave: 65536 is all the way round, so this is a third of a degree at most.
	const float kWave[kPlaces] = { 4, 8, 20, 32, 40, 48, 52, 56, 58, 56, 52, 48, 40, 32, 16, 4,
		-8, -16, -24, -32, -40, -48, -52, -56, -58, -56, -52, -48, -40, -32, -16, -4 };
	const float kWholeTurn = 65536.0f;
	const float kAsDamaged = 2.0f;
	const float kArcadeFramesPerSecond = 60.0f;
	const float kMetresPerSecondToKmh = 3.6f;

	bool IsHornet(const RacerInfo& racer)
	{
		static const char* const s_wanted = getenv("SART_HORNETSHAKE");
		static const bool s_isOn = s_wanted != 0 && strcmp(s_wanted, "1") == 0;
		return s_isOn && racer.m_hash == HASH_segabot;
	}

	// The arcade game counts in whole numbers, and so its steps do too.
	int PlacesPerArcadeFrame(int kmh)
	{
		if (kmh == 0)
		{
			return 0;
		}
		return kmh < 150 ? kmh / 64 + 1 : (kmh - 50) / 32;
	}
}

// This game has more steps a second than the arcade game, so it also comes between two places of the wave.
void HornetShake::Update(const RacerInfo& racer, float metresPerSecond, float seconds)
{
	if (!IsHornet(racer))
	{
		return;
	}
	const int kmh = static_cast<int>(fabsf(metresPerSecond) * kMetresPerSecondToKmh);
	m_place = fmodf(m_place + PlacesPerArcadeFrame(kmh) * kArcadeFramesPerSecond * seconds, static_cast<float>(kPlaces));
}

void HornetShake::Turn(const RacerInfo& racer, SlSimdMath::SlMatrix4& car) const
{
	if (!IsHornet(racer))
	{
		return;
	}
	using namespace SlSimdMath;
	const int place = static_cast<int>(m_place);
	const float past = m_place - static_cast<float>(place);
	const float height = kWave[place % kPlaces] * (1.0f - past) + kWave[(place + 1) % kPlaces] * past;
	const float angle = kAsDamaged * height / kWholeTurn * 2.0f * kPi;
	SlVec right, up, forward;
	QuaternionRows(QuaternionAxisAngle(SlVec(1.0f, 0.0f, 0.0f, 0.0f), angle * 0.5f), right, up, forward);
	const SlMat turned = Multiply(SlMat(right, up, forward, SlVec(0.0f, 0.0f, 0.0f, 1.0f)), car);
	for (int row = 0; row < 4; ++row)
	{
		turned.r[row].Store(car.row[row]);
	}
}
