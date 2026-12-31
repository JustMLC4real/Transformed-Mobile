// Handing out a large piece of memory in small ones.
#pragma once
#include "driver.h"
#include <map>

namespace justvk
{
	// Which parts of a piece are free.
	class Ranges
	{
	public:
		explicit Ranges(u64 size) : m_free{{0, size}}, m_size(size) {}

		// False: there is no room.
		bool Take(u64 size, u64 alignment, u64& at);
		void Give(u64 at, u64 size);

		u64 Free() const;

		bool IsEmpty() const { return m_free.size() == 1 && m_free.begin()->second == m_size; }

	private:
		std::map<u64, u64> m_free; // from where, how much
		u64 m_size;
	};
} // namespace justvk
