// The codes of different lengths that MPEG-1 video is written in: short ones for what comes often.
#pragma once
#include <cstddef>
#include <cstdint>

namespace movie
{
	struct Code
	{
		const char* bits; // as text, "0101"
		int value;
	};

	// Finds a code by looking at as many bits as the longest one has.
	template <int kLongest>
	class CodeTable
	{
	public:
		struct Entry
		{
			int16_t value = -1;
			uint8_t length = 0; // in bits; 0: no code starts like this
		};

		template <size_t kCount>
		CodeTable(const Code (&codes)[kCount])
		{
			for (const Code& code : codes)
			{
				Add(code);
			}
		}

		Entry At(uint32_t bits) const { return m_entries[bits]; }

	private:
		// Fills every place whose first bits are this code.
		void Add(const Code& code)
		{
			int length = 0, bits = 0;
			for (const char* bit = code.bits; *bit; ++bit, ++length)
			{
				bits = bits * 2 + (*bit - '0');
			}
			const int unused = kLongest - length;
			for (int rest = 0; rest < 1 << unused; ++rest)
			{
				Entry& entry = m_entries[(bits << unused) + rest];
				entry.value = int16_t(code.value);
				entry.length = uint8_t(length);
			}
		}

		Entry m_entries[1 << kLongest];
	};

	// What a macroblock (16x16 pixels) brings, as flags.
	enum MacroblockFlag
	{
		kNewQuantizer = 1,
		kUsesPast = 2,   // made from the picture before
		kUsesNext = 4,   // made from the picture after
		kHasPattern = 8, // says which of its blocks are corrected
		kIntra = 16      // stands on its own
	};

	// The code for how many macroblocks further the next one is can also be one of these.
	const int kStuffing = 98; // means nothing
	const int kFurther = 99;  // add kFurtherBy, and another code follows
	const int kFurtherBy = 33;

	// A coefficient's code gives how many zeroes go before it and its size; its sign is the bit after it.
	const int kEndOfBlock = 0x7fff;
	const int kRawCoefficient = 0x7ffe; // the zeroes and the coefficient follow as plain numbers

	constexpr int ZeroesAndSize(int zeroes, int size)
	{
		return zeroes * 64 + size;
	}

	constexpr int ZeroesOf(int code)
	{
		return code >> 6;
	}

	constexpr int SizeOf(int code)
	{
		return code & 63;
	}

	struct Codes
	{
		CodeTable<11> step;
		CodeTable<6> macroblock[3]; // the flags; for each kind of picture
		CodeTable<9> pattern;       // which of the six blocks are corrected: 32 the first, 1 the last
		CodeTable<10> motion;
		CodeTable<9> lumaBits; // how many bits a mean's difference has
		CodeTable<10> chromaBits;
		CodeTable<16> coefficient;

		static const Codes& Get(); // made when they are first needed

	private:
		Codes();
	};
} // namespace movie
