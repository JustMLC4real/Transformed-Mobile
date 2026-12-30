// A stand-in for Microsoft's <intrin.h>: instructions that the game asks for by name. SSE's are in xmmintrin.h and
// emmintrin.h.
#pragma once
#include "xmmintrin.h"
#include "emmintrin.h"

// the time: not the processor's own cycles but Android's counter, which runs at one speed
static inline unsigned long long __rdtsc()
{
	unsigned long long time;
	__asm__ volatile("mrs %0, cntvct_el0" : "=r"(time));
	return time;
}

#define _ReadWriteBarrier() __asm__ volatile("" ::: "memory")
#define __debugbreak() __builtin_trap()

static inline void __movsd(unsigned int* to, const unsigned int* from, size_t count)
{
	for (size_t i = 0; i < count; ++i)
	{
		to[i] = from[i];
	}
}
