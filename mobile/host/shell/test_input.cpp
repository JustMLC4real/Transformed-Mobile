// Plays the player in test runs without the app, by what is in the environment:
//
//   SASRT_TOUCH="start,x,y,x2,y2,seconds;..."   fingers. Each goes down at its start time (seconds since the start),
//                                               slides from x,y to x2,y2 (thousandths of the picture) in the first
//                                               third of its time and stays there until it ends.
//   SASRT_TILT="right,back"                     how the device is tilted, in degrees
#include "test_input.h"
#include "run.h"
#include <algorithm>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

namespace
{
	// ---- fingers

	struct Finger
	{
		enum State
		{
			kWaits,
			kIsDown,
			kIsUp
		};

		double start, x, y, endX, endY, seconds;
		State state;
	};

	// Windows' flags
	const int kMoves = 1, kGoesDown = 2, kGoesUp = 4, kTouches = 8;

	std::vector<Finger> ReadFingers(const char* text)
	{
		std::vector<Finger> fingers;
		while (text && *text)
		{
			Finger finger = {};
			if (sscanf(text, "%lf,%lf,%lf,%lf,%lf,%lf", &finger.start, &finger.x, &finger.y, &finger.endX, &finger.endY,
					&finger.seconds) != 6)
			{
				Fatal("SASRT_TOUCH: %s", text);
			}
			fingers.push_back(finger);
			text = strchr(text, ';');
			if (text)
			{
				++text;
			}
		}
		return fingers;
	}

	// Writes the finger's id, x, y and flags at this moment.
	void Move(Finger& finger, int id, double now, int* idXYFlags)
	{
		const bool isNew = finger.state == Finger::kWaits;
		const bool isOver = now > finger.start + finger.seconds;
		const double part = isNew ? 0 : std::min((now - finger.start) / (finger.seconds / 3), 1.0);
		const int x = int((finger.x + (finger.endX - finger.x) * part) * g_windowWidth / 1000);
		const int y = int((finger.y + (finger.endY - finger.y) * part) * g_windowHeight / 1000);
		idXYFlags[0] = id;
		idXYFlags[1] = x;
		idXYFlags[2] = y;
		idXYFlags[3] = isNew ? kGoesDown | kTouches : isOver ? kGoesUp : kMoves | kTouches;
		if (isNew || isOver)
		{
			Log("finger %d %s at %d, %d", id, isOver ? "up" : "down", x, y);
		}
		finger.state = isOver && !isNew ? Finger::kIsUp : Finger::kIsDown;
	}

	void* MoveFingers(void*)
	{
		const int kMostFingers = 10;
		std::vector<Finger> fingers = ReadFingers(getenv("SASRT_TOUCH"));
		for (;;)
		{
			usleep(4000);
			const double now = Seconds();
			int values[kMostFingers * 4];
			int count = 0;
			for (size_t i = 0; i < fingers.size() && count < kMostFingers; ++i)
			{
				if (fingers[i].state != Finger::kIsUp && now >= fingers[i].start)
				{
					Move(fingers[i], int(i) + 1, now, values + count * 4);
					++count;
				}
			}
			if (count)
			{
				HostTouch(values, count);
			}
		}
	}

	// ---- tilting

	int h_HasTilt()
	{
		return getenv("SASRT_TILT") != nullptr;
	}

	void h_WantTilt() {}

	// As in app/tilt.cpp: down, in g, along the picture's right, its up, and out of the screen.
	int h_Tilt(float* down)
	{
		const char* const tilt = getenv("SASRT_TILT");
		if (!tilt)
		{
			return 0;
		}
		float right = 0, back = 0;
		sscanf(tilt, "%f,%f", &right, &back);
		const float kRadiansPerDegree = float(M_PI) / 180;
		right *= kRadiansPerDegree;
		back *= kRadiansPerDegree;
		down[0] = sinf(right);
		down[1] = -cosf(right) * cosf(back);
		down[2] = -cosf(right) * sinf(back);
		return 1;
	}

	const Export testTilt[] = {
		{"h_HasTilt", (void*)&h_HasTilt},
		{"h_WantTilt", (void*)&h_WantTilt},
		{"h_Tilt", (void*)&h_Tilt},
	};
	EXPORTS(testTilt);
} // namespace

void StartTestFingers()
{
	if (getenv("SASRT_TOUCH"))
	{
		pthread_t thread;
		pthread_create(&thread, nullptr, MoveFingers, nullptr);
	}
}
