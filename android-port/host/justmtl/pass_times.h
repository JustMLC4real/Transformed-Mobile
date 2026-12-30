// How long each step of drawing takes: JustMTL doesn't measure that yet.
#pragma once
#include "driver.h"

namespace justmtl::pass_times
{
	inline u32 Measure(u32)
	{
		return 0;
	}

	inline void EndFrame() {}
} // namespace justmtl::pass_times
