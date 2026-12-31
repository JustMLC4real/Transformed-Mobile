// Included before every file of the guest (scripts/build_guest.py, -include): what Microsoft's compiler and C library
// have and clang with Android's headers has not. The game's source counts on these without including anything for them.
#pragma once

// The game on a phone or tablet, Android's or Apple's: what the port changed in Re-Transformed's source is between these.
// Only what is of one of the two is asked for by __ANDROID__ or __APPLE__.
#define SASRT_MOBILE 1

// ---- the compiler's own words

#define __forceinline inline __attribute__((always_inline))

// the calling conventions of x86: ARM64 has one
#define __cdecl
#define __stdcall
#define __fastcall
#define __thiscall

// no structured exceptions: the guarded calls cannot fault here
#define __try
#define __except(x) if (false)

// ---- the C library's headers, which Microsoft's bring along

#include <cmath>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <stddef.h>
#include <float.h>
#include <malloc.h>
#include <wchar.h>

// ---- functions with another name

#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _snprintf snprintf
#define _vsnprintf vsnprintf
#define sscanf_s sscanf
#define strtok_s strtok_r

inline unsigned long long _strtoui64(const char* text, char** end, int base)
{
	return strtoull(text, end, base);
}

// ---- text into a buffer of a known size. Microsoft's versions stop the program when it doesn't fit; these cut it off

typedef int errno_t;
#define _TRUNCATE ((size_t)-1)

__attribute__((format(printf, 3, 4))) static inline int sprintf_s(char* to, size_t size, const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int length = vsnprintf(to, size, format, arguments);
	va_end(arguments);
	return length;
}

template <size_t N>
__attribute__((format(printf, 2, 3))) inline int sprintf_s(char (&to)[N], const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int length = vsnprintf(to, N, format, arguments);
	va_end(arguments);
	return length;
}

// most: how many characters at most, without the closing zero
__attribute__((format(printf, 4, 5))) static inline int _snprintf_s(
	char* to, size_t size, size_t most, const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int length = vsnprintf(to, most < size ? most + 1 : size, format, arguments);
	va_end(arguments);
	return length;
}

template <size_t N>
__attribute__((format(printf, 3, 4))) inline int _snprintf_s(char (&to)[N], size_t most, const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int length = vsnprintf(to, most < N ? most + 1 : N, format, arguments);
	va_end(arguments);
	return length;
}

static inline errno_t strncpy_s(char* to, size_t size, const char* from, size_t most)
{
	size_t length = strnlen(from, most);
	if (length >= size)
	{
		length = size - 1;
	}
	memcpy(to, from, length);
	to[length] = 0;
	return 0;
}

template <size_t N>
inline errno_t strncpy_s(char (&to)[N], const char* from, size_t most)
{
	return strncpy_s(to, N, from, most);
}

static inline errno_t strcpy_s(char* to, size_t size, const char* from)
{
	return strncpy_s(to, size, from, _TRUNCATE);
}

template <size_t N>
inline errno_t strcpy_s(char (&to)[N], const char* from)
{
	return strncpy_s(to, N, from, _TRUNCATE);
}

static inline errno_t strncat_s(char* to, size_t size, const char* from, size_t most)
{
	size_t length = strnlen(to, size);
	return strncpy_s(to + length, size - length, from, most);
}

static inline errno_t strcat_s(char* to, size_t size, const char* from)
{
	return strncat_s(to, size, from, _TRUNCATE);
}

template <size_t N>
inline errno_t strcat_s(char (&to)[N], const char* from)
{
	return strncat_s(to, N, from, _TRUNCATE);
}

static inline errno_t _itoa_s(int value, char* to, size_t size, int radix)
{
	snprintf(to, size, radix == 16 ? "%x" : "%d", value);
	return 0;
}

template <size_t N>
inline errno_t _itoa_s(int value, char (&to)[N], int radix)
{
	return _itoa_s(value, to, N, radix);
}

// ---- wide text (guest/src/runtime/text_functions.cpp)

extern "C"
{
	int _wcsicmp(const wchar_t*, const wchar_t*);
	int swscanf_s(const wchar_t*, const wchar_t*, ...);
}

// ---- files

static inline errno_t fopen_s(FILE** file, const char* name, const char* mode)
{
	*file = fopen(name, mode);
	return *file ? 0 : 2; // ENOENT
}

extern "C" FILE* _wfopen(const wchar_t*, const wchar_t*);

// how others may use the file meanwhile: Android has no such thing
#define _fsopen(name, mode, sharing) fopen(name, mode)
#define _SH_DENYWR 0x20
#define _SH_DENYNO 0x40

// ---- memory and threads

// The game reads a little past the end of some blocks (Re-Transformed's docs/MasterFindings.md lists where). On Windows there
// is always something there; behind a large block here there may be nothing, and then that is a crash.
static inline void* _aligned_malloc(size_t size, size_t alignment)
{
	const size_t kReadPastEnd = 128;
	void* memory;
	const size_t least = alignment < sizeof(void*) ? sizeof(void*) : alignment;
	return posix_memalign(&memory, least, size + kReadPastEnd) ? nullptr : memory;
}

static inline void _aligned_free(void* memory)
{
	free(memory);
}

extern "C" uintptr_t _beginthreadex(
	void* security, unsigned stackSize, unsigned (*start)(void*), void* argument, unsigned flags, unsigned* id);
