#include "pass_times.h"
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <vector>

namespace justmtl::pass_times
{
	namespace
	{
		constexpr u32 kUsualFrames = 100;

		struct Step
		{
			double seconds = 0;
			u32 times = 0;
			size_t place; // among those of a frame
		};

		std::atomic<u32> s_wanted{getenv("SASRT_PASSTIMES") ? kUsualFrames : 0};
		std::mutex s_lock;
		std::map<std::string, Step> s_steps;
		u32 s_frames;
		double s_lastEnd; // of the step before, in seconds

		void Tell()
		{
			std::vector<std::pair<std::string, Step>> steps(s_steps.begin(), s_steps.end());
			std::sort(steps.begin(), steps.end(),
				[](const auto& a, const auto& b) { return a.second.place < b.second.place; });
			double all = 0;
			for (const auto& [name, step] : steps)
			{
				all += step.seconds;
			}
			Log("PASSTIMES frame %.2f ms, the mean of %u", all * 1000 / s_frames, s_frames);
			for (const auto& [name, step] : steps)
			{
				Log("PASS %6.2f ms  %5.2f times  %s", step.seconds * 1000 / s_frames, double(step.times) / s_frames,
					name.c_str());
			}
		}
	} // namespace

	u32 Measure(u32 frames)
	{
		if (frames)
		{
			s_wanted = frames;
		}
		return s_wanted;
	}

	bool IsWanted()
	{
		return s_wanted;
	}

	void Add(id<MTLCommandBuffer> commands, const std::string& of)
	{
		const std::string name = of; // (the block has to have its own)
		[commands addCompletedHandler:^(id<MTLCommandBuffer> done) {
			std::lock_guard<std::mutex> hold(s_lock);
			const auto [step, isNew] = s_steps.try_emplace(name);
			if (isNew)
			{
				step->second.place = s_steps.size();
			}
			// (they overlap: one waits for another, or its vertices are done while pixels of that are still drawn)
			step->second.seconds += std::max(done.GPUEndTime - std::max(done.GPUStartTime, s_lastEnd), 0.0);
			s_lastEnd = std::max(s_lastEnd, done.GPUEndTime);
			++step->second.times;
		}];
	}

	void EndFrame()
	{
		if (!s_wanted)
		{
			return;
		}
		std::lock_guard<std::mutex> hold(s_lock);
		++s_frames;
		if (!--s_wanted)
		{
			Tell();
			s_steps.clear();
			s_frames = 0;
			s_wanted = getenv("SASRT_PASSTIMES") ? kUsualFrames : 0;
		}
	}
} // namespace justmtl::pass_times
