#include "sound.h"
#include <cmath>

namespace sound
{
	// FNV-1 with 32 bits.
	Id Hash(const char* name)
	{
		Id hash = 2166136261u;
		for (; *name; ++name)
		{
			const uint8_t letter = *name >= 'A' && *name <= 'Z' ? *name + 32 : *name;
			hash = hash * 16777619u ^ letter;
		}
		return hash;
	}

	int64_t ToFrames(double milliseconds)
	{
		return llround(milliseconds * kSampleRate / 1000);
	}

	float ToGain(float decibels)
	{
		return decibels <= -96 ? 0 : powf(10, decibels / 20);
	}

	float ToDecibels(float gain)
	{
		return gain <= 0.000016f ? -96.3f : 20 * log10f(gain);
	}
} // namespace sound
