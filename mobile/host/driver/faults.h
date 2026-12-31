// Faults of drivers, done on purpose on a chip that has none of them.
#pragma once
#include "functions.h"

namespace driver
{
	// The function that goes wrong as SASRT_FAULT says, or the given one. hasSlots: the programs have their samplers in
	// slots, so they aren't refused for looking one up.
	PFN_vkVoidFunction FaultyProc(const Driver& driver, const char* name, PFN_vkVoidFunction given, bool hasSlots);
} // namespace driver
