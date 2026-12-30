// Steering by tilting the device: which way is down, as the picture lies on the screen.
// The game asks for it on its main thread. The sensor runs only while the player steers with it.
#include "tilt.h"
#include "run.h"
#include <algorithm>
#include <android/looper.h>
#include <android/sensor.h>
#include <atomic>

namespace
{
	const float kGravity = 9.81f;
	const int kFastestMicroseconds = 8000; // between two values
	const double kStillWanted = 2;         // seconds after the game last asked for it

	std::atomic<int> g_quarterTurns;
	std::atomic<double> g_wantedAt{-10};

	ASensorManager* Manager()
	{
		static ASensorManager* const manager = ASensorManager_getInstanceForPackage("");
		return manager;
	}

	const ASensor* FindSensor()
	{
		if (!Manager())
		{
			return nullptr;
		}
		const ASensor* const gravity = ASensorManager_getDefaultSensor(Manager(), ASENSOR_TYPE_GRAVITY);
		return gravity ? gravity : ASensorManager_getDefaultSensor(Manager(), ASENSOR_TYPE_ACCELEROMETER);
	}

	const ASensor* Sensor()
	{
		static const ASensor* const sensor = FindSensor();
		return sensor;
	}

	// The sensor on or off, as the game wants it.
	ASensorEventQueue* FollowGame()
	{
		static ASensorEventQueue* queue;
		static bool isOn;
		if (SteersByTilting() == isOn)
		{
			return queue;
		}
		isOn = !isOn;
		Log("the tilt sensor: %s", isOn ? "on" : "off");
		if (!queue)
		{
			ALooper* const looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
			queue = ASensorManager_createEventQueue(Manager(), looper, 1, nullptr, nullptr);
		}
		if (isOn)
		{
			ASensorEventQueue_enableSensor(queue, Sensor());
			ASensorEventQueue_setEventRate(
				queue, Sensor(), std::max(kFastestMicroseconds, ASensor_getMinDelay(Sensor())));
		}
		else
		{
			ASensorEventQueue_disableSensor(queue, Sensor());
		}
		return queue;
	}

	int h_HasTilt()
	{
		return Sensor() != nullptr;
	}

	void h_WantTilt()
	{
		g_wantedAt = Seconds();
	}

	// Down, in g: along the picture's right, its up, and out of the screen.
	int h_Tilt(float* down)
	{
		static float last[3] = {0, -0.7f, -0.7f}; // (as a device is held, until the sensor has spoken)
		if (!Sensor())
		{
			return 0;
		}
		ASensorEventQueue* const queue = FollowGame();
		ASensorEvent event;
		while (queue && ASensorEventQueue_getEvents(queue, &event, 1) > 0)
		{
			// (Android gives the opposite direction, along the device's own sides)
			const float x = -event.acceleration.x / kGravity;
			const float y = -event.acceleration.y / kGravity;
			switch (g_quarterTurns)
			{
			case 0:
				last[0] = x;
				last[1] = y;
				break;
			case 1:
				last[0] = -y;
				last[1] = x;
				break;
			case 2:
				last[0] = -x;
				last[1] = -y;
				break;
			case 3:
				last[0] = y;
				last[1] = -x;
				break;
			}
			last[2] = -event.acceleration.z / kGravity;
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

void SetPictureTurns(int quarterTurns)
{
	g_quarterTurns = quarterTurns & 3;
}

bool SteersByTilting()
{
	return Seconds() - g_wantedAt < kStillWanted;
}
