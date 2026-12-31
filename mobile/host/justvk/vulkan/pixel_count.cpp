#include "pixel_count.h"
#include "work.h"
#include <deque>

namespace justvk
{
	namespace
	{
		constexpr u32 kQueriesInPool = 256;

		// Places for counts, given back when they have been read.
		struct SparePlace
		{
			VkQueryPool pool;
			u32 index;
			u64 batch; // that used it last
		};

		std::deque<SparePlace> s_spare; // the longest ago first
	} // namespace

	bool PixelCount::Add()
	{
		if (s_spare.empty() || !g_work.IsDone(s_spare.front().batch))
		{
			VkQueryPoolCreateInfo info = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
			info.queryType = VK_QUERY_TYPE_OCCLUSION;
			info.queryCount = kQueriesInPool;
			VkQueryPool pool = VK_NULL_HANDLE;
			if (!Check(vk.CreateQueryPool(g_chip.device, &info, nullptr, &pool), "vkCreateQueryPool"))
			{
				return false;
			}
			for (u32 i = 0; i < kQueriesInPool; ++i)
			{
				s_spare.push_front({pool, i, 0});
			}
		}
		const SparePlace place = s_spare.front();
		s_spare.pop_front();
		m_places.push_back({place.pool, place.index});
		vk.CmdResetQueryPool(g_work.Before(), place.pool, place.index, 1);
		return true;
	}

	void PixelCount::Start(Commands commands)
	{
		if (Add())
		{
			const Place& place = m_places.back();
			vk.CmdBeginQuery(commands, place.pool, place.index,
				g_chip.features.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
			m_isCounting = true;
		}
	}

	void PixelCount::Stop(Commands commands)
	{
		if (m_isCounting)
		{
			vk.CmdEndQuery(commands, m_places.back().pool, m_places.back().index);
			m_isCounting = false;
		}
	}

	u64 PixelCount::Take()
	{
		u64 sum = 0;
		for (const Place& place : m_places)
		{
			u64 pixels = 0;
			vk.GetQueryPoolResults(g_chip.device, place.pool, place.index, 1, sizeof(pixels), &pixels, sizeof(pixels),
				VK_QUERY_RESULT_64_BIT);
			sum += pixels;
		}
		Forget();
		return sum;
	}

	void PixelCount::Forget()
	{
		for (const Place& place : m_places)
		{
			s_spare.push_back({place.pool, place.index, g_work.Now()});
		}
		m_places.clear();
	}
} // namespace justvk
