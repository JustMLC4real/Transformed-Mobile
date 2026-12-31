#include "show_times.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <mutex>

namespace justmtl::show_times
{
	namespace
	{
		constexpr u32 kFrames = 300;
		constexpr double kRefresh = 1.0 / 60; // seconds
		constexpr int kMostRefreshes = 4;     // that are counted apart

		struct Times
		{
			std::array<double, 2> waits{}, longest{}; // of each kind: seconds
			std::array<u32, kMostRefreshes + 1> refreshes{};     // how many frames stayed on the screen for so many
			double work = 0, longestWork = 0;                    // of the chip, for a frame
			u32 frames = 0, slowFrames = 0;                      // slow: the chip worked longer than a refresh
		};

		std::mutex s_lock;
		Times s_times;
		double s_lastShown;
		double s_work, s_lastEnd; // of the frame that the chip is at, and of all until now

		void Tell()
		{
			const Times& t = s_times;
			const double toMean = 1000.0 / t.frames;
			Log("SHOWTIMES of %u frames: on the screen for 1 refresh %u, 2: %u, 3: %u, more: %u; the chip %.1f ms (longest %.1f, %u "
				"over a refresh); waited for a picture %.2f ms (longest %.1f), for the chip %.2f ms "
				"(longest %.1f)",
				t.frames, t.refreshes[1], t.refreshes[2], t.refreshes[3], t.refreshes[4], t.work * toMean, t.longestWork * 1000,
				t.slowFrames, t.waits[0] * toMean, t.longest[0] * 1000, t.waits[1] * toMean,
				t.longest[1] * 1000);
			s_times = {};
		}

		void NoteShown(double shown)
		{
			std::lock_guard<std::mutex> hold(s_lock);
			if (shown && s_lastShown)
			{
				const int refreshes = int((shown - s_lastShown) / kRefresh + .5);
				++s_times.refreshes[size_t(std::clamp(refreshes, 1, kMostRefreshes))];
			}
			s_lastShown = shown;
		}
	} // namespace

	bool IsWanted()
	{
		static const bool s_isWanted = getenv("SASRT_SHOWTIMES");
		return s_isWanted;
	}

	void Add(Wait wait, u64 nanoseconds)
	{
		std::lock_guard<std::mutex> hold(s_lock);
		const double seconds = double(nanoseconds) / 1e9;
		s_times.waits[size_t(wait)] += seconds;
		s_times.longest[size_t(wait)] = std::max(s_times.longest[size_t(wait)], seconds);
	}

	void Follow(id<CAMetalDrawable> picture)
	{
		[picture addPresentedHandler:^(id<MTLDrawable> shown) { NoteShown(shown.presentedTime); }];
	}

	void AddWork(double start, double end, bool isLast)
	{
		std::lock_guard<std::mutex> hold(s_lock);
		// (they overlap: the vertices of one are done while pixels of the one before are still drawn)
		s_work += std::max(end - std::max(start, s_lastEnd), 0.0);
		s_lastEnd = std::max(s_lastEnd, end);
		if (!isLast)
		{
			return;
		}
		s_times.work += s_work;
		s_times.longestWork = std::max(s_times.longestWork, s_work);
		s_times.slowFrames += s_work > kRefresh;
		s_work = 0;
		if (++s_times.frames == kFrames)
		{
			Tell();
		}
	}
} // namespace justmtl::show_times
