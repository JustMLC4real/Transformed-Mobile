// The part of Android's C library that the game can't call by its own name, as it has functions with those names itself
// (guest/src/runtime/text_functions.cpp), and the clock, which goes differently in Visual C++'s library.
#include "guest.h"
#include <algorithm>
#include <cstdlib>
#include <ctime>

namespace
{
	// For the game's own printf and scanf: numbers with a fraction come here.
	int h_FormatDouble(char* out, u32 size, const char* format, double value)
	{
		return snprintf(out, size, format, value);
	}

	double h_ParseDouble(const char* text, u32 length)
	{
		char copy[400];
		length = std::min(length, u32(sizeof copy - 1));
		memcpy(copy, text, length);
		copy[length] = 0;
		return strtod(copy, nullptr);
	}

	// Visual C++: milliseconds since the start.
	clock_t C_clock()
	{
		timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		return i32(now.tv_sec * 1000 + now.tv_nsec / 1000000);
	}

	const Export crtNumbers[] = {
		{"h_FormatDouble", (void*)&h_FormatDouble},
		{"h_ParseDouble", (void*)&h_ParseDouble},
		{"clock", (void*)&C_clock},
	};
	EXPORTS(crtNumbers);
} // namespace
