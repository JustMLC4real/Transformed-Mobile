// Faults of drivers, done on purpose on a chip that has none of them.
#pragma once
#include "vk_functions.h"

namespace dxvk::vkcompat
{
	// The function that goes wrong as SASRT_FAULT says, or the given one.
	PFN_vkVoidFunction FaultyProc(const Driver& driver, const char* name, PFN_vkVoidFunction given);
} // namespace dxvk::vkcompat
