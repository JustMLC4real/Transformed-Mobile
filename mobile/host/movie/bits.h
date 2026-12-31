// Reading whole numbers and single bits from a movie's data. The highest bit and the highest byte come first.
#pragma once
#include "codes.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace movie
{
	inline int ReadBig16(const uint8_t* at)
	{
		return at[0] << 8 | at[1];
	}

	inline uint32_t ReadBig32(const uint8_t* at)
	{
		return uint32_t(at[0]) << 24 | at[1] << 16 | at[2] << 8 | at[3];
	}

	class BitReader
	{
	public:
		BitReader(const uint8_t* data, size_t size) : m_data(data), m_size(size) {}

		// The next bits (1 to 32), without going on; zeroes beyond the end.
		uint32_t Peek(int count) const
		{
			const size_t byte = m_at >> 3;
			uint64_t next = 0;
			if (byte + 8 <= m_size)
			{
				memcpy(&next, m_data + byte, 8);
				next = __builtin_bswap64(next);
			}
			else
			{
				for (size_t i = byte; i < byte + 8; ++i)
				{
					next = next << 8 | (i < m_size ? m_data[i] : 0);
				}
			}
			return uint32_t(next << (m_at & 7) >> (64 - count));
		}

		uint32_t Get(int count)
		{
			const uint32_t value = Peek(count);
			m_at += count;
			return value;
		}

		// What the next code stands for, or -1 when there is no such code: the data is damaged then.
		template <int kLongest>
		int Get(const CodeTable<kLongest>& codes)
		{
			const auto entry = codes.At(Peek(kLongest));
			if (!entry.length)
			{
				m_isDamaged = true;
				return -1;
			}
			m_at += entry.length;
			return entry.value;
		}

		// Goes to just after the next marker (the bytes 0, 0, 1 and what kind of part follows). False: there is none.
		bool FindMarker(int& kind)
		{
			for (size_t byte = (m_at + 7) >> 3; byte + 4 <= m_size; ++byte)
			{
				if (!m_data[byte] && !m_data[byte + 1] && m_data[byte + 2] == 1)
				{
					kind = m_data[byte + 3];
					m_at = (byte + 4) * 8;
					return true;
				}
			}
			return false;
		}

		bool IsAtEnd() const { return m_at >= m_size * 8; }

		bool IsDamaged() const { return m_isDamaged; }

		void SetDamaged() { m_isDamaged = true; }

	private:
		const uint8_t* m_data;
		size_t m_size;
		size_t m_at = 0; // in bits
		bool m_isDamaged = false;
	};
} // namespace movie
