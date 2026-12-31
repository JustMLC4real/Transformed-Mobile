#include "ranges.h"
#include <iterator>
#include <numeric>

namespace justvk
{
	bool Ranges::Take(u64 size, u64 alignment, u64& at)
	{
		for (auto range = m_free.begin(); range != m_free.end(); ++range)
		{
			const u64 start = range->first, room = range->second;
			at = (start + alignment - 1) / alignment * alignment;
			if (at + size > start + room)
			{
				continue;
			}
			m_free.erase(range);
			if (at > start)
			{
				m_free[start] = at - start;
			}
			if (at + size < start + room)
			{
				m_free[at + size] = start + room - at - size;
			}
			return true;
		}
		return false;
	}

	void Ranges::Give(u64 at, u64 size)
	{
		auto next = m_free.lower_bound(at);
		if (next != m_free.end() && next->first == at + size)
		{
			size += next->second;
			next = m_free.erase(next);
		}
		if (next != m_free.begin())
		{
			const auto before = std::prev(next);
			if (before->first + before->second == at)
			{
				before->second += size;
				return;
			}
		}
		m_free.emplace_hint(next, at, size);
	}

	u64 Ranges::Free() const
	{
		return std::accumulate(
			m_free.begin(), m_free.end(), u64(0), [](u64 sum, const auto& range) { return sum + range.second; });
	}
} // namespace justvk
