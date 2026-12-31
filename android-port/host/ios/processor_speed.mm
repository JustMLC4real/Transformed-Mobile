#include "processor_speed.h"
#include "apple.h"
#include "guest.h"
#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <numeric>
#include <pthread.h>
#include <random>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <vector>

namespace
{
	const int kSums = 200000;                 // each waits for the one before it
	const int kPlaces = (16 << 20) / 64;      // of 64 bytes: far more than a processor keeps by itself
	const int kReads = 2000;                  // each tells where the next one is
	const useconds_t kPause = 100000;         // between two looks

	std::mutex g_lock;
	std::vector<double> g_sums, g_reads; // nanoseconds for one

	// (only while this thread has a processor)
	double NanosecondsUsed()
	{
		timespec used;
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &used);
		return used.tv_sec * 1e9 + used.tv_nsec;
	}

	struct alignas(64) Place
	{
		int next;
	};

	// One round along all places, in no order that can be foreseen.
	std::vector<Place> MakeRound()
	{
		std::vector<int> order(kPlaces);
		std::iota(order.begin(), order.end(), 0);
		std::shuffle(order.begin(), order.end(), std::mt19937(1));
		std::vector<Place> places(kPlaces);
		for (int i = 0; i < kPlaces; ++i)
		{
			places[size_t(order[size_t(i)])].next = order[size_t((i + 1) % kPlaces)];
		}
		return places;
	}

	void Look()
	{
		pthread_setname_np("processor speed");
		pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); // on a fast core, as the game's
		const std::vector<Place> places = MakeRound();
		int place = 0;
		volatile u64 kept = 1;
		while (true)
		{
			usleep(kPause);
			const double start = NanosecondsUsed();
			u64 sum = kept;
			for (int i = 0; i < kSums; ++i)
			{
				sum = sum * 6364136223846793005u + 1442695040888963407u;
			}
			kept = sum;
			const double middle = NanosecondsUsed();
			for (int i = 0; i < kReads; ++i)
			{
				place = places[size_t(place)].next;
			}
			kept = kept + u64(place);
			const double end = NanosecondsUsed();
			std::lock_guard<std::mutex> hold(g_lock);
			g_sums.push_back((middle - start) / kSums);
			g_reads.push_back((end - middle) / kReads);
		}
	}

	double MiddleOf(std::vector<double>& values)
	{
		std::sort(values.begin(), values.end());
		return values.empty() ? 0 : values[values.size() / 2];
	}

	bool IsWanted()
	{
		static const bool s_isWanted = getenv("SASRT_PROCESSORSPEED");
		return s_isWanted;
	}
} // namespace

void StartProcessorSpeed()
{
	if (IsWanted())
	{
		std::thread(Look).detach();
	}
}

void ReportProcessorSpeed()
{
	if (!IsWanted())
	{
		return;
	}
	static const char* const kHeat[] = {"nominal", "fair", "serious", "critical"};
	NSProcessInfo* const info = NSProcessInfo.processInfo;
	std::lock_guard<std::mutex> hold(g_lock);
	const double sum = MiddleOf(g_sums), read = MiddleOf(g_reads);
	Log("PROCESSOR a sum takes %.2f ns (from %.2f to %.2f), a read from memory %.0f ns; heat %s, low power mode %s", sum,
		g_sums.empty() ? 0 : g_sums.front(), g_sums.empty() ? 0 : g_sums.back(), read, kHeat[info.thermalState & 3],
		info.lowPowerModeEnabled ? "on" : "off");
	g_sums.clear();
	g_reads.clear();
}
