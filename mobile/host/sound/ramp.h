// A value that goes to another in a straight line: a fade.
#pragma once
#include "sound.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	struct Ramp
	{
		float value = 1, target = 1;
		float step = 0; // for each frame

		void GoTo(float newTarget, float milliseconds)
		{
			target = newTarget;
			step = milliseconds <= 0 ? 0 : fabsf(target - value) / (milliseconds * kSampleRate / 1000);
			if (step == 0)
			{
				value = target;
			}
		}

		// From silence up to full.
		void FadeIn(float milliseconds)
		{
			value = 0;
			GoTo(1, milliseconds);
		}

		float Advance(int frames)
		{
			if (value < target)
			{
				value = std::min(target, value + step * frames);
			}
			else if (value > target)
			{
				value = std::max(target, value - step * frames);
			}
			return value;
		}
	};
} // namespace sound
