#include "pass_times.h"
#include "work.h"
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <map>

namespace justvk::pass_times
{
	namespace
	{
		constexpr u32 kStamps = 4096;
		constexpr u32 kAlways = 100; // frames for a mean

		struct Step
		{
			u64 batch, frame;
			u32 stamp, place; // in the pool, and in the frame
			std::string name;
		};

		struct Sum
		{
			double milliseconds = 0, places = 0;
			u32 count = 0;
		};

		bool IsAlways()
		{
			static const bool s_isAlways = getenv("SASRT_PASSTIMES");
			return s_isAlways;
		}

		std::atomic<u32> s_wanted{IsAlways() ? kAlways : 0};
		VkQueryPool s_pool;
		std::deque<Step> s_steps; // not read yet, the oldest first
		std::map<std::string, Sum> s_sums;
		u64 s_frame, s_firstFrame, s_last;
		u32 s_next, s_place;

		void Read()
		{
			while (!s_steps.empty() && g_work.IsDone(s_steps.front().batch))
			{
				const Step step = std::move(s_steps.front());
				s_steps.pop_front();
				u64 time = 0;
				if (vk.GetQueryPoolResults(g_chip.device, s_pool, step.stamp, 1, sizeof(time), &time, sizeof(time),
						VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
				{
					continue;
				}
				if (s_last && time > s_last)
				{
					Sum& sum = s_sums[step.name];
					sum.milliseconds += double(time - s_last) * double(g_chip.properties.limits.timestampPeriod) / 1e6;
					sum.places += step.place;
					++sum.count;
				}
				s_last = time;
			}
		}

		void Tell(u32 frames)
		{
			std::vector<std::pair<double, std::string>> lines;
			double all = 0;
			for (const auto& [name, sum] : s_sums)
			{
				char text[200];
				snprintf(
					text, sizeof(text), "PASS %.3f ms  x%.2f  ", sum.milliseconds / frames, double(sum.count) / frames);
				lines.push_back({sum.places / sum.count, text + name});
				all += sum.milliseconds;
			}
			std::sort(lines.begin(), lines.end());
			Log("PASSTIMES of %u frames: %.2f ms", frames, all / frames);
			for (const auto& line : lines)
			{
				Log("%s", line.second.c_str());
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
		return s_wanted.load(std::memory_order_relaxed);
	}

	void Add(VkCommandBuffer commands, const std::string& name)
	{
		if (!s_pool)
		{
			VkQueryPoolCreateInfo info = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
			info.queryType = VK_QUERY_TYPE_TIMESTAMP;
			info.queryCount = kStamps;
			if (!Check(vk.CreateQueryPool(g_chip.device, &info, nullptr, &s_pool), "vkCreateQueryPool"))
			{
				s_wanted = 0;
				return;
			}
		}
		if (s_steps.size() + 1 >= kStamps)
		{
			return;
		}
		vk.CmdResetQueryPool(g_work.Before(), s_pool, s_next, 1);
		vk.CmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s_pool, s_next);
		s_steps.push_back({g_work.Now(), s_frame, s_next, s_place++, name});
		s_next = (s_next + 1) % kStamps;
	}

	void EndFrame()
	{
		++s_frame;
		s_place = 0;
		if (!IsWanted())
		{
			s_firstFrame = s_frame;
			return;
		}
		Read();
		const u32 frames = u32(s_frame - s_firstFrame);
		if (frames >= s_wanted)
		{
			Tell(frames);
			s_sums.clear();
			s_firstFrame = s_frame;
			s_wanted = IsAlways() ? kAlways : 0;
		}
	}
} // namespace justvk::pass_times
