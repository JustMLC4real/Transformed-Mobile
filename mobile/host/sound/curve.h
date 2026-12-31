// A curve of a sound bank: turns a value of the game, or a distance, into a volume, a pitch, ...
#pragma once
#include <cstdint>
#include <vector>

namespace sound
{
	struct Curve
	{
		struct Point
		{
			float x, y;
			uint32_t shape; // how the curve goes on to the next point: a CurveShape
		};

		std::vector<Point> points; // by rising x
		// The points of volumes are kept as a part of the full loudness: 0 for no change, -1 for silence.
		bool isVolume = false;

		float At(float x) const;    // of a volume: in decibels
		float RawAt(float x) const; // as the points have it
	};
} // namespace sound
