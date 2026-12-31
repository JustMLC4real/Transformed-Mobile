// For testing: all frames of a while, as they were shown, in a file in the app's documents. It shows what flickers, which
// screenshots don't: those are too far apart. The map of the shadows goes in a second one, burst_shadow.raw, in 256
// greys only: less than one of those can be the whole difference between sun and shadow. Only with SASRT_BURST=<first frame>,<how many>; dev/ios/flicker.c looks at it.
#pragma once
#include "picture.h"

namespace justmtl::burst
{
	bool IsWanted();
	// A step ended that drew only depth, with so many drawings: the largest is taken for the map of the shadows.
	void NoteShadows(Picture& depth, u32 draws);
	// The frame was sent off, and is about to be shown.
	void Look(Picture& window);
} // namespace justmtl::burst
