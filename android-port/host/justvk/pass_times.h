// How long the graphics chip takes for each step of drawing, the mean of a number of frames, in the log: at the end of
// the app's device test, or of every hundred frames with SASRT_PASSTIMES=1.
#pragma once
#include "driver.h"
#include <string>

namespace justvk::pass_times
{
	// So many frames from now on. 0 only asks. Gives how many are still wanted: 0 when it is done. For any thread.
	u32 Measure(u32 frames);
	bool IsWanted();

	// name: which step it was. Outside of any step.
	void Add(VkCommandBuffer commands, const std::string& name);
	void EndFrame();
} // namespace justvk::pass_times
