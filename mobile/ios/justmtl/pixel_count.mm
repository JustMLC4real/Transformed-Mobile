#include "pixel_count.h"
#include "work.h"
#include <deque>

namespace justmtl
{
	namespace
	{
		constexpr u32 kPlaces = 8192; // (a step can't reach further than 64 KB)

		struct SparePlace
		{
			u32 index;
			u64 batch; // that used it last
		};

		std::deque<SparePlace> s_spare; // the longest ago first
	} // namespace

	id<MTLBuffer> PixelCount::Counts()
	{
		static id<MTLBuffer> const s_counts = []
		{
			for (u32 i = 0; i < kPlaces; ++i)
			{
				s_spare.push_back({i, 0});
			}
			return [g_chip.device newBufferWithLength:kPlaces * sizeof(u64) options:MTLResourceStorageModeShared];
		}();
		return s_counts;
	}

	void PixelCount::Start(Commands commands)
	{
		u64* const counts = static_cast<u64*>(Counts().contents);
		if (s_spare.empty() || !g_work.IsDone(s_spare.front().batch))
		{
			return; // (thousands at once: it counts nothing)
		}
		const u32 place = s_spare.front().index;
		s_spare.pop_front();
		m_places.push_back(place);
		counts[place] = 0;
		[commands setVisibilityResultMode:MTLVisibilityResultModeCounting offset:place * sizeof(u64)];
	}

	void PixelCount::Stop(Commands commands)
	{
		[commands setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
	}

	u64 PixelCount::Take()
	{
		u64 sum = 0;
		for (const u32 place : m_places)
		{
			sum += static_cast<const u64*>(Counts().contents)[place];
		}
		Forget();
		return sum;
	}

	void PixelCount::Forget()
	{
		for (const u32 place : m_places)
		{
			s_spare.push_back({place, g_work.Now()});
		}
		m_places.clear();
	}
} // namespace justmtl
