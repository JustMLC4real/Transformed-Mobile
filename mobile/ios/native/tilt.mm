// Steering by tilting the device, with Core Motion: which way is down, as the picture lies on the screen. As
// android/native/tilt.cpp does for Android. The sensor runs only while the player steers with it.
#include "tilt.h"
#include "apple.h"
#include "run.h"
#include <algorithm>
#include <atomic>

namespace
{
	const double kStillWanted = 2; // seconds after the game last asked for it

	std::atomic<bool> g_isTurned; // the device lies with its home button on the left
	double g_wantedAt = -10;

	CMMotionManager* Manager()
	{
		static CMMotionManager* const manager = [] {
			CMMotionManager* const made = [CMMotionManager new];
			made.deviceMotionUpdateInterval = 1 / 120.0;
			return made;
		}();
		return manager;
	}

	int h_HasTilt()
	{
		return Manager().deviceMotionAvailable;
	}

	void h_WantTilt()
	{
		g_wantedAt = Seconds();
	}

	void FollowGame()
	{
		const bool isWanted = Seconds() - g_wantedAt < kStillWanted;
		if (isWanted == Manager().deviceMotionActive)
		{
			return;
		}
		Log("the tilt sensor: %s", isWanted ? "on" : "off");
		if (isWanted)
		{
			[Manager() startDeviceMotionUpdates];
		}
		else
		{
			[Manager() stopDeviceMotionUpdates];
		}
	}

	// Down, in g: along the picture's right, its up, and out of the screen.
	int h_Tilt(float* down)
	{
		static float last[3] = {0, -0.7f, -0.7f}; // (as a device is held, until the sensor has spoken)
		if (!h_HasTilt())
		{
			return 0;
		}
		@autoreleasepool
		{
			FollowGame();
			if (CMDeviceMotion* const motion = Manager().deviceMotion)
			{
				// (iOS tells it along the device's own sides: x to its right, y to its top, as it stands upright)
				const CMAcceleration gravity = motion.gravity;
				const float turn = g_isTurned ? -1 : 1;
				last[0] = float(-gravity.y) * turn;
				last[1] = float(gravity.x) * turn;
				last[2] = float(gravity.z);
			}
		}
		std::copy(last, last + 3, down);
		return 1;
	}

	const Export tilt[] = {
		{"h_HasTilt", (void*)&h_HasTilt},
		{"h_WantTilt", (void*)&h_WantTilt},
		{"h_Tilt", (void*)&h_Tilt},
	};
	EXPORTS(tilt);
} // namespace

void SetPictureTurned(bool isTurned)
{
	g_isTurned = isTurned;
}
