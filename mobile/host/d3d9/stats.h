// How often each Direct3D method is called and how long it takes, for SASRT_D3D_STATS=1. HostD3DReport puts it in the
// log.
#pragma once
#include "guest.h"
#include <atomic>

namespace d3d9
{
	extern std::atomic<bool> g_isCounting;

	u64 Nanoseconds(); // of a clock that never jumps

	// One for each method: a static in its function, that adds itself to the list.
	struct Stat
	{
		const char* name;
		std::atomic<u64> calls{0};
		std::atomic<u64> time{0}; // nanoseconds
		Stat* next;

		explicit Stat(const char* name);
	};

	// Adds the time until the end of the block it stands in.
	class Timer
	{
	public:
		explicit Timer(Stat& stat)
			: m_stat(__builtin_expect(g_isCounting.load(std::memory_order_relaxed), 0) ? &stat : nullptr)
		{
			if (m_stat)
			{
				m_start = Nanoseconds();
			}
		}

		~Timer()
		{
			if (m_stat)
			{
				m_stat->time += Nanoseconds() - m_start;
				++m_stat->calls;
			}
		}

	private:
		Stat* m_stat; // nullptr: nothing is counted
		u64 m_start;
	};

	// Counts how much is locked of which buffers. kind: "vertices" or "indices".
	void CountBufferLock(const char* kind, bool isWhole, u32 bufferSize, u32 usage, u32 flags, u32 lockedSize);
} // namespace d3d9
