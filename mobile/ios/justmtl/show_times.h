// Where a frame waits on its way to the screen, for looking: with SASRT_SHOWTIMES=1 in the log, each three hundred frames.
#pragma once
#include "driver.h"

namespace justmtl::show_times
{
	enum class Wait
	{
		kPicture, // for one of the window's pictures to be free
		kChip     // for the chip, when the game is too far ahead of it
	};

	bool IsWanted();
	void Add(Wait wait, u64 nanoseconds);

	// Before it is sent off.
	void Follow(id<CAMetalDrawable> picture);
	// The chip did a batch, from start to end in seconds. isLast: of a frame.
	void AddWork(double start, double end, bool isLast);
} // namespace justmtl::show_times
