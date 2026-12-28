// Lets the game's code run on a processor without the newer instructions for threads (old_processor.cpp).
#pragma once
#include "guest.h"

// Before the code is made executable.
void FitCodeToProcessor(u32* code, u32 codeSize);
