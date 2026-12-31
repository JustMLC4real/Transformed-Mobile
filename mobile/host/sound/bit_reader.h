// Takes numbers of any length in bits from data, the lowest bit first, as Vorbis packs them.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace sound
{
	// How many bits a value takes; 0 for 0.
	inline unsigned BitsIn(uint32_t value)
	{
		unsigned bits = 0;
		while (value)
		{
			++bits;
			value >>= 1;
		}
		return bits;
	}

	class BitReader
	{
	public:
		BitReader(const void* data, size_t bytes) : m_data(static_cast<const uint8_t*>(data)), m_size(bytes * 8) {}

		// The next bits (at most 32) without taking them; zeros after the end.
		uint32_t Peek(unsigned bits) const
		{
			const size_t firstByte = m_position >> 3;
			uint64_t value = 0;
			for (unsigned i = 0; i < 5; ++i)
			{
				if (firstByte + i < m_size >> 3)
				{
					value |= uint64_t(m_data[firstByte + i]) << (8 * i);
				}
			}
			return uint32_t(value >> (m_position & 7) & ((1ull << bits) - 1));
		}

		void Skip(unsigned bits)
		{
			m_position += bits;
			if (m_position > m_size)
			{
				m_isPastEnd = true;
				m_position = m_size;
			}
		}

		uint32_t Take(unsigned bits)
		{
			const uint32_t value = bits ? Peek(bits) : 0;
			Skip(bits);
			return value;
		}

		// Vorbis's own kind: 21 bits of number, 10 of exponent and a sign.
		float TakeFloat()
		{
			const uint32_t packed = Take(32);
			const double number = packed & 0x1fffff;
			const int exponent = int(packed >> 21 & 0x3ff) - 788;
			return float(ldexp(packed >> 31 ? -number : number, exponent));
		}

		// More was asked than there is, or a code that doesn't exist: nothing more of this can be trusted.
		bool IsPastEnd() const { return m_isPastEnd; }

		void SetPastEnd() { m_isPastEnd = true; }

		// Whether everything has been taken, up to the filling of the last byte.
		bool IsUsedUp() const { return !m_isPastEnd && m_size - m_position <= 7; }

	private:
		const uint8_t* m_data;
		size_t m_size, m_position = 0; // in bits
		bool m_isPastEnd = false;
	};
} // namespace sound
