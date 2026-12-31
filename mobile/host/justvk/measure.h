// What the Vulkan part does and how long that takes, for looking: with SASRT_VKLOG=1 in the log, each five seconds.
#pragma once
#include "driver.h"
#include <atomic>
#include <time.h>

namespace justvk
{
	enum class Counter : u8
	{
		kFrames,
		kBatches,
		kPasses,
		kDraws,
		kPipelinesBound,
		kPipelinesMade,
		kWaits,
		kFills,
		kFilledBytes,
		kLocksMoved,
		kSetsMade,
		kCount
	};

	extern bool g_isMeasuring;
	extern std::atomic<u64> g_counts[int(Counter::kCount)], g_times[int(Counter::kCount)]; // nanoseconds

	inline u64 Nanoseconds()
	{
		timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		return u64(now.tv_sec) * 1000000000 + now.tv_nsec;
	}

	inline void Count(Counter what, u64 number = 1)
	{
		if (g_isMeasuring)
		{
			g_counts[int(what)] += number;
		}
	}

	// Counts one, and how long it takes until this goes away.
	class Timed
	{
	public:
		explicit Timed(Counter what) : m_what(what), m_start(g_isMeasuring ? Nanoseconds() : 0) {}

		~Timed()
		{
			if (g_isMeasuring)
			{
				Count(m_what);
				g_times[int(m_what)] += Nanoseconds() - m_start;
			}
		}

	private:
		const Counter m_what;
		const u64 m_start;
	};

	void StartMeasuring();
	// Once a frame.
	void Report();
} // namespace justvk
