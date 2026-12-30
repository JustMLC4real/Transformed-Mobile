// A stand-in for Microsoft's <intrin.h>: instructions that the game asks for by name. SSE's are in xmmintrin.h and
// emmintrin.h.
#pragma once
#include "xmmintrin.h"
#include "emmintrin.h"

// the time: not the processor's own cycles but a counter that runs at one speed
static inline unsigned long long __rdtsc()
{
	unsigned long long time;
#ifdef __x86_64__ // (a simulator)
	unsigned low, high;
	__asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
	time = (unsigned long long)high << 32 | low;
#else
	__asm__ volatile("mrs %0, cntvct_el0" : "=r"(time));
#endif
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
