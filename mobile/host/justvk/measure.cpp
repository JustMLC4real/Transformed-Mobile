#include "measure.h"
#include "memory.h"
#include <cstdlib>

namespace justvk
{
	bool g_isMeasuring;
	std::atomic<u64> g_counts[int(Counter::kCount)], g_times[int(Counter::kCount)];

	void StartMeasuring()
	{
		g_isMeasuring = getenv("SASRT_VKLOG");
	}

	void Report()
	{
		if (!g_isMeasuring)
		{
			return;
		}
		static u64 s_start = Nanoseconds();
		const u64 kPeriod = 5000000000;
		Count(Counter::kFrames);
		if (Nanoseconds() - s_start < kPeriod)
		{
			return;
		}
		s_start = Nanoseconds();
		static const char* const kNames[] = {"frames", "batches", "passes", "draws", "pipelines bound",
			"pipelines made", "waits", "fills", "bytes filled", "locks moved", "sets made"};
		std::string text;
		for (int i = 0; i < int(Counter::kCount); ++i)
		{
			char part[100];
			const u64 count = g_counts[i].exchange(0), time = g_times[i].exchange(0);
			snprintf(part, sizeof(part), time ? "%s %llu (%.1f ms), " : "%s %llu, ", kNames[i],
				(unsigned long long)count, double(time) / 1e6);
			text += part;
		}
		Log("%s", text.c_str());
		LogMemory();
	}
} // namespace justvk
