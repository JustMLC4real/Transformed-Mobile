#pragma once
#include "vk_functions.h"

namespace dxvk::vkcompat
{
	// The function that stands in for this one of a driver without nullDescriptor, or nullptr when the driver's will
	// do.
	PFN_vkVoidFunction EmptySlotsProc(const Driver& driver, const char* name);

	// The buffer of zeroes; empty when the driver takes empty slots.
	VkBuffer ZeroBuffer();
} // namespace dxvk::vkcompat
