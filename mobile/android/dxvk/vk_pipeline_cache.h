// Keeps what the driver's compiler makes, so that it is not made again at every start. On a PC the driver does so by
// itself; on Android it is the app's work.
#pragma once
#include "vk_functions.h"
#include <string>

namespace dxvk::vkcompat
{
	// Where what is to be kept for the video chip goes, or empty when nothing is.
	std::string CacheFolder();

	// The function that DXVK gets for a name, or null when it has nothing to do with this. next: what DXVK would get
	// otherwise, which the function from here calls.
	PFN_vkVoidFunction PipelineCacheProc(const Driver& driver, const char* name, PFN_vkVoidFunction next);
} // namespace dxvk::vkcompat
