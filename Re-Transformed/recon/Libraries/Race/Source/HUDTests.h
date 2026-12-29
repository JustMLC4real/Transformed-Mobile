#pragma once
// Not in the original: tests of the race screen on Android, off unless their environment variable is set.
//   SART_GIVE=weapon,shots;weapon,shots;...   all racers get each of these items in turn, three seconds each
//   SART_HUDTEST=1   the race screen's messages one after the other, from the start of a race on
namespace HUD { class HUDManager; }

namespace HUDTests
{
	void Update(HUD::HUDManager* manager, float deltaTime);
}
