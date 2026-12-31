// The game's side of the app's device test (host/app/device_test.cpp has the rest, and says when): it holds the world
// still, takes over the settings of the next picture level, and lets the world go again.
#include "HeldWorld.h"
#include "ParityTest.h"
#include "SeCore/Common/SeTickRate.h"

extern "C" int h_TestAfterUpdate(); // true: the world is to be held from now on
extern "C" int h_TestHolds();
extern "C" int h_TestNewLevel(); // true: the environment has the settings of another level

void PcGameSettings_ApplyPictureAgain(); // PcGameSettings.cpp

namespace
{
	const unsigned int kRacing = 2; // SeTickRate::g_statRace from the start of the race on

	bool s_isHeld;
} // namespace

void HeldWorld_AfterUpdate()
{
	ParityTest_AfterUpdate();
	if (SeTickRate::g_statRace >= kRacing && h_TestAfterUpdate() != 0)
	{
		s_isHeld = true;
	}
}

bool HeldWorld_IsHeld()
{
	return s_isHeld || ParityTest_HoldsWorld();
}

void HeldWorld_BeforeFrame()
{
	ParityTest_BeforeFrame();
	if (h_TestNewLevel() != 0)
	{
		PcGameSettings_ApplyPictureAgain();
	}
	s_isHeld = s_isHeld && h_TestHolds() != 0;
}
