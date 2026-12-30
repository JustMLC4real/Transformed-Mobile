// What of this part's own ways of drawing can be turned off, for testing. (JustVK's file of this name is about the mistakes of
// Android's drivers, which Metal hasn't.)
#pragma once
#include "driver.h"

namespace justmtl
{
	struct Ways
	{
		bool notDirect;    // SASRT_DIRECT=0: the window's pictures aren't drawn to, but copied to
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
