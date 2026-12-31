// How long the graphics chip takes for each step of drawing, the mean of a number of frames, in the log: at the end of the app's
// device test, or of every hundred frames with SASRT_PASSTIMES=1. Metal tells the time of a whole list of commands only, so each
// step gets one of its own meanwhile; that makes a frame take somewhat longer.
#pragma once
#include "driver.h"
#include <string>

namespace justmtl::pass_times
{
	// So many frames from now on. 0 only asks. Gives how many are still wanted: 0 when it is done. For any thread.
	u32 Measure(u32 frames);
	bool IsWanted();

	// commands: a list with one step, which isn't sent off yet. name: which step it is.
	void Add(id<MTLCommandBuffer> commands, const std::string& name);
	void EndFrame();
} // namespace justmtl::pass_times
