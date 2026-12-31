// The code books of Vorbis: what each code of bits stands for, a number (an "entry") and mostly also a list of values.
// Wwise leaves the books out of the sounds; all sounds share one set, which is in the game's program (codebooks_file).
#pragma once
#include "bit_reader.h"
#include <cstddef>
#include <vector>

namespace sound
{
	class Codebook
	{
	public:
		// Reads the short form that Wwise keeps them in; false when it is damaged.
		bool Read(BitReader& bits);

		// The entry of the next code; -1 at the end of the data.
		int Decode(BitReader& bits) const;

		// How many values an entry has, or how many small numbers it holds.
		unsigned Dimensions() const { return m_dimensions; }

		bool HasValues() const { return !m_values.empty(); }

		const float* ValuesOf(int entry) const { return &m_values[size_t(entry) * m_dimensions]; }

	private:
		// Codes come with their first bit lowest, so whatever follows a short code is in the higher bits.
		struct ShortCode
		{
			uint16_t entry;
			uint8_t length; // 0: it is a longer one
		};

		struct LongCode
		{
			uint32_t code;
			uint8_t length;
			uint32_t entry;
		};

		static const unsigned kShortLength = 10, kShortCodes = 1 << kShortLength;

		bool ReadLengths(BitReader& bits, std::vector<uint8_t>& lengths) const;
		void ReadValues(BitReader& bits);
		unsigned ValuesPerDimension() const;
		bool MakeCodes(const std::vector<uint8_t>& lengths);
		void AddCode(uint32_t code, unsigned length, unsigned entry);

		unsigned m_dimensions = 0, m_entries = 0;
		std::vector<float> m_values; // of all entries in turn
		ShortCode m_shortCodes[kShortCodes] = {};
		std::vector<LongCode> m_longCodes;
	};

	struct CodebookSet
	{
		static const unsigned kBooks = 598;
		static const size_t kOffsetBytes = (kBooks + 1) * 4;

		const uint8_t* data = nullptr;
		std::vector<uint32_t> offsets; // in data, of each book and of the end; empty when there is no set

		// file: the offsets, and then the books. It must stay where it is.
		void Use(const uint8_t* file);
	};
} // namespace sound
