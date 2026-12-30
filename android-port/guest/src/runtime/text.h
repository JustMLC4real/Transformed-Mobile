// What the C library's text functions are made of: text_functions.cpp has the functions that the game calls,
// text_format.cpp does the work of printf and text_scan.cpp that of scanf. They stand in for Android's own.
//
// The formats are Visual C++'s: %I64d, %S, a long of 32 bits, %p in upper case. Numbers with a fraction go to the host,
// already apart from the rest of the text.
#pragma once
#include <windows.h>

namespace text
{
	// What is in front of the letter of a %d or %s.
	enum class Size
	{
		Plain,
		Short,  // h
		Byte,   // hh
		Long,   // l and w: 32 bits like a plain one; for a text or a fraction it does make a difference
		Bits64, // ll, I64, j and q
	};

	Size ReadSize(const char*& format); // and moves the format past it

	inline bool IsDigit(char c)
	{
		return c >= '0' && c <= '9';
	}

	// Gives the length that the whole text has, also when it doesn't fit in the room at to.
	int Format(char* to, size_t room, const char* format, va_list arguments, bool isWideFormat);

	// Gives how many values were filled in; -1 when the text ended before the first.
	int Scan(const char* from, const char* format, va_list arguments);
} // namespace text
