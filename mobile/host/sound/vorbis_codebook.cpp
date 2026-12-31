#include "vorbis_codebook.h"
#include <cstring>

namespace sound
{
	namespace
	{
		const unsigned kLongestCode = 32;

		uint32_t Reversed(uint32_t code)
		{
			uint32_t reversed = 0;
			for (unsigned i = 0; i < 32; ++i)
			{
				reversed |= (code >> i & 1) << (31 - i);
			}
			return reversed;
		}
	} // namespace

	bool Codebook::Read(BitReader& bits)
	{
		m_dimensions = bits.Take(4);
		m_entries = bits.Take(14);
		if (!m_dimensions || !m_entries)
		{
			return false;
		}
		std::vector<uint8_t> lengths(m_entries, 0);
		if (!ReadLengths(bits, lengths))
		{
			return false;
		}
		if (bits.Take(1))
		{
			ReadValues(bits);
		}
		return MakeCodes(lengths);
	}

	// How many bits the code of each entry has; 0: the entry isn't used.
	bool Codebook::ReadLengths(BitReader& bits, std::vector<uint8_t>& lengths) const
	{
		const bool isByRisingLength = bits.Take(1);
		if (isByRisingLength)
		{
			unsigned length = bits.Take(5) + 1;
			for (unsigned entry = 0; entry < m_entries; ++length)
			{
				unsigned count = bits.Take(BitsIn(m_entries - entry));
				if (entry + count > m_entries || length > kLongestCode)
				{
					return false;
				}
				while (count--)
				{
					lengths[entry++] = uint8_t(length);
				}
			}
			return true;
		}
		const unsigned size = bits.Take(3);
		const bool hasUnused = bits.Take(1);
		for (uint8_t& length : lengths)
		{
			if (!hasUnused || bits.Take(1))
			{
				length = uint8_t(bits.Take(size) + 1);
			}
		}
		return true;
	}

	// Each dimension has the same few values; an entry's number, written in that base, says which of them it has.
	void Codebook::ReadValues(BitReader& bits)
	{
		const float lowest = bits.TakeFloat();
		const float step = bits.TakeFloat();
		const unsigned size = bits.Take(4) + 1;
		const bool isAddedToLast = bits.Take(1);
		std::vector<uint32_t> steps(ValuesPerDimension());
		for (uint32_t& value : steps)
		{
			value = bits.Take(size);
		}
		m_values.resize(size_t(m_entries) * m_dimensions);
		for (unsigned entry = 0; entry < m_entries; ++entry)
		{
			float last = 0;
			unsigned divisor = 1;
			for (unsigned dimension = 0; dimension < m_dimensions; ++dimension)
			{
				const float value = steps[entry / divisor % steps.size()] * step + lowest + last;
				m_values[entry * m_dimensions + dimension] = value;
				if (isAddedToLast)
				{
					last = value;
				}
				divisor *= unsigned(steps.size());
			}
		}
	}

	// The largest number of which the power of the dimensions fits in the entries.
	unsigned Codebook::ValuesPerDimension() const
	{
		const auto fits = [this](unsigned count)
		{
			double entries = 1;
			for (unsigned i = 0; i < m_dimensions; ++i)
			{
				entries *= count;
			}
			return entries <= m_entries;
		};
		unsigned count = unsigned(floor(pow(double(m_entries), 1.0 / m_dimensions)));
		while (fits(count + 1))
		{
			++count;
		}
		while (count && !fits(count))
		{
			--count;
		}
		return count;
	}

	// Only the lengths are given: each entry in turn has the lowest code of its length that is still free.
	bool Codebook::MakeCodes(const std::vector<uint8_t>& lengths)
	{
		uint32_t freeCodes[kLongestCode + 1] = {}; // of each length, with the first bit highest; 0: none is free
		bool isFirst = true;
		for (unsigned entry = 0; entry < m_entries; ++entry)
		{
			const unsigned length = lengths[entry];
			if (!length)
			{
				continue;
			}
			uint32_t code = 0;
			if (isFirst)
			{
				isFirst = false;
				for (unsigned i = 1; i <= length; ++i)
				{
					freeCodes[i] = 1u << (32 - i);
				}
			}
			else
			{
				unsigned branch = length;
				while (branch && !freeCodes[branch])
				{
					--branch;
				}
				if (!branch)
				{
					return false;
				}
				code = freeCodes[branch];
				freeCodes[branch] = 0;
				for (unsigned i = length; i > branch; --i)
				{
					freeCodes[i] = code + (1u << (32 - i));
				}
			}
			AddCode(Reversed(code), length, entry);
		}
		return true;
	}

	void Codebook::AddCode(uint32_t code, unsigned length, unsigned entry)
	{
		if (length > kShortLength)
		{
			m_longCodes.push_back({code, uint8_t(length), entry});
			return;
		}
		for (uint32_t bits = code; bits < kShortCodes; bits += 1u << length)
		{
			m_shortCodes[bits] = {uint16_t(entry), uint8_t(length)};
		}
	}

	int Codebook::Decode(BitReader& bits) const
	{
		const ShortCode& shortCode = m_shortCodes[bits.Peek(kShortLength)];
		if (shortCode.length)
		{
			bits.Skip(shortCode.length);
			return bits.IsPastEnd() ? -1 : shortCode.entry;
		}
		const uint32_t next = bits.Peek(32);
		for (const LongCode& longCode : m_longCodes)
		{
			const uint32_t mask = longCode.length == 32 ? 0xffffffff : (1u << longCode.length) - 1;
			if (longCode.code == (next & mask))
			{
				bits.Skip(longCode.length);
				return bits.IsPastEnd() ? -1 : int(longCode.entry);
			}
		}
		bits.SetPastEnd();
		return -1;
	}

	void CodebookSet::Use(const uint8_t* file)
	{
		offsets.resize(kBooks + 1);
		memcpy(offsets.data(), file, kOffsetBytes);
		data = file + kOffsetBytes;
	}
} // namespace sound
