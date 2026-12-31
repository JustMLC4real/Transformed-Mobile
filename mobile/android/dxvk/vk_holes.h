// Leaves, fences and the like are cut out by the pixel's program, which throws the pixels of the holes away. Some
// drivers get that wrong; these are other ways to say the same.
#pragma once
#include "vk_functions.h"

namespace dxvk::vkcompat
{
	// The functions that change such programs, over what the driver has, when g_missing says so; else that itself.
	PFN_vkVoidFunction HolesProc(const char* name, PFN_vkVoidFunction given);
} // namespace dxvk::vkcompat
