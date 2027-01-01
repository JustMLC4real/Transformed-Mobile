// What of this part's own ways of drawing can be turned on or off, for testing. (JustVK's file of this name is about the
// mistakes of Android's drivers, which Metal hasn't.)
#pragma once
#include "driver.h"

namespace justmtl
{
	struct Ways
	{
		bool notDirect;    // SASRT_DIRECT=0: the window's pictures aren't drawn to, but copied to
		bool fastMath;     // off with SASRT_FASTMATH=0: numbers may be rounded in another way than the text says, and are never infinite
		bool usesHalves;   // SASRT_HALVES=1: half precision where the game's shaders ask for it
		bool keepsDepth;   // SASRT_KEEPDEPTH=1: the depth that the game set is in each step, also in one that doesn't use it
		bool keepsHoles;   // SASRT_WHOLE=0: a shader that may leave pixels out is taken to do so always
		bool cutsAtDepth;  // SASRT_LONGSTEPS=0: another step whenever reading the depth and drawing with it take turns
		bool drawsAtOnce;  // SASRT_DRAWSATONCE=1: the thread that draws gives Metal its commands itself (notes.h)
		bool stencilMarks; // SASRT_NOMARKS=1: the game leaves out steps that write only stencil or depth
	};

	extern Ways g_ways;

	// Whether a program can blend by a second colour of its own (D3DBLEND_SRCCOLOR2).
	enum class BlendsTwo : u32
	{
		kNo,
		kYes
	};

	inline BlendsTwo GetBlendsTwo()
	{
		return BlendsTwo::kYes;
	}

	void ChooseWays();

	// Where what is worth keeping between two starts goes.
	std::string CacheFolder();
} // namespace justmtl
