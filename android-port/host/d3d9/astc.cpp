// Both kinds of blocks have two end colours and a weight for each of 16 pixels, so a block goes over as it is: DXT1 and
// an even alpha without loss that counts. An alpha that changes within a block (DXT2-5) gets 4 steps between its own
// least and most in place of 8, and end colours in 48 steps.
//
// An ASTC block, 128 bits:
//    0  how the weights are stored (11 bits)
//   11  how many pairs of end colours there are, less one (2 bits, here 0)
//   13  what the end colours are (4 bits)
//   17  the end colours, from here up
//  127  the weights, from here down, with their bits the other way round
// When the alpha has weights of its own, 2 bits just below the weights say for which of the four channels those are.
// The colours get the bits that are left. How finely they are stored isn't written in the block: it is the finest that
// fits, by the standard's tables, and whoever reads the block works it out the same way.
#include "astc.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace astc
{
	namespace
	{
		typedef uint8_t u8;
		typedef uint32_t u32;

		const int kPixels = dxt::kBlockPixels;

		// How the weights are stored: 4x4 of them, each in this many steps.
		const int kModeOfFourSteps = 0x42, kModeOfThreeSteps = 0x51;
		const int kModeWithAlphaWeights = 0x400; // added to those
		const int kTwoRgbaColours = 12;
		const int kAlphaChannel = 3;

		const int kModeAt = 0, kColourKindAt = 13, kColoursAt = 17, kLastBit = 127;

		// The bits of a block, written once each.
		class Block
		{
		public:
			void Put(int at, u32 value, int count)
			{
				for (int i = 0; i < count; ++i)
				{
					SetBit(at + i, value >> i & 1);
				}
			}

			void PutColour(u32 value, int count)
			{
				Put(m_colourAt, value, count);
				m_colourAt += count;
			}

			void PutWeight(u32 value, int count)
			{
				for (int i = 0; i < count; ++i)
				{
					SetBit(m_weightAt--, value >> i & 1);
				}
			}

			// After the last weight.
			void PutAlphaChannel() { Put(m_weightAt - 1, kAlphaChannel, 2); }

			void Write(u8* out) const { memcpy(out, m_bytes, kBlockBytes); }

		private:
			void SetBit(int at, int bit) { m_bytes[at >> 3] |= u8(bit << (at & 7)); }

			u8 m_bytes[kBlockBytes] = {};
			int m_colourAt = kColoursAt, m_weightAt = kLastBit;
		};

		// ASTC packs five digits of 0 to 2 in 8 bits. This is the standard's rule to get them out again.
		void UnpackTrits(int packed, int digits[5])
		{
			const auto bit = [](int value, int number)
			{
				return value >> number & 1;
			};
			int rest;
			if ((packed >> 2 & 7) == 7)
			{
				rest = (packed >> 5 & 7) << 2 | (packed & 3);
				digits[4] = digits[3] = 2;
			}
			else
			{
				rest = packed & 31;
				if ((packed >> 5 & 3) == 3)
				{
					digits[4] = 2;
					digits[3] = bit(packed, 7);
				}
				else
				{
					digits[4] = bit(packed, 7);
					digits[3] = packed >> 5 & 3;
				}
			}
			if ((rest & 3) == 3)
			{
				digits[2] = 2;
				digits[1] = bit(rest, 4);
				digits[0] = bit(rest, 3) << 1 | (bit(rest, 2) & ~bit(rest, 3));
			}
			else if ((rest >> 2 & 3) == 3)
			{
				digits[2] = 2;
				digits[1] = 2;
				digits[0] = rest & 3;
			}
			else
			{
				digits[2] = bit(rest, 4);
				digits[1] = rest >> 2 & 3;
				digits[0] = bit(rest, 1) << 1 | (bit(rest, 0) & ~bit(rest, 1));
			}
		}

		struct Tables
		{
			u8 packedTrits[243]; // for the digits d0 + 3 d1 + 9 d2 + 27 d3 + 81 d4
			u8 valueOf48[48];    // 0 to 255, for each of the 48 steps
			u8 nearestOf48[256]; // the step that is nearest to a value

			Tables()
			{
				MakePackedTrits();
				MakeSteps();
			}

		private:
			void MakePackedTrits()
			{
				memset(packedTrits, 255, sizeof(packedTrits));
				for (int packed = 255; packed >= 0; --packed) // several give the same digits: the lowest stays
				{
					int digits[5];
					UnpackTrits(packed, digits);
					if (std::all_of(digits, digits + 4, [](int digit) { return digit < 3; }))
					{
						const int number = digits[0] + 3 * digits[1] + 9 * digits[2] + 27 * digits[3] + 81 * digits[4];
						packedTrits[number] = u8(packed);
					}
				}
			}

			// The standard's rule for values of 4 bits and a digit.
			void MakeSteps()
			{
				for (int step = 0; step < 48; ++step)
				{
					const int digit = step >> 4, lowest = step & 1, others = step >> 1 & 7;
					int value = digit * 22 + (others << 6 | others);
					value ^= lowest ? 511 : 0;
					valueOf48[step] = u8((lowest ? 128 : 0) | value >> 2);
				}
				for (int value = 0; value < 256; ++value)
				{
					int nearest = 999;
					for (int step = 0; step < 48; ++step)
					{
						const int distance = abs(valueOf48[step] - value);
						if (distance < nearest)
						{
							nearest = distance;
							nearestOf48[value] = u8(step);
						}
					}
				}
			}
		};

		const Tables& GetTables()
		{
			static const Tables tables;
			return tables;
		}

		// Writes values that have a digit of 0 to 2 above their `bits` bits. Of each five the digits are packed
		// together, and the parts of that go between the bits of the values.
		template <class Put>
		void PutWithTrits(const u8* values, int count, int bits, Put put)
		{
			static const int kPartAt[5] = {0, 2, 4, 5, 7}, kPartBits[5] = {2, 2, 1, 2, 1};
			for (int first = 0; first < count; first += 5)
			{
				const int inGroup = std::min(5, count - first);
				int digits = 0, worth = 1;
				for (int i = 0; i < inGroup; ++i, worth *= 3)
				{
					digits += (values[first + i] >> bits) * worth;
				}
				const int packed = GetTables().packedTrits[digits];
				for (int i = 0; i < inGroup; ++i)
				{
					put(values[first + i] & ((1 << bits) - 1), bits);
					put(packed >> kPartAt[i], kPartBits[i]);
				}
			}
		}

		// In how many steps the end colours are stored.
		enum class ColourSteps
		{
			k256, // when the alpha has no weights of its own
			k128, // when it has, in 3 steps
			k48   // when it has, in 4 steps
		};

		u8 ToStep(ColourSteps steps, u8 value)
		{
			switch (steps)
			{
			case ColourSteps::k256:
				return value;
			case ColourSteps::k128:
				return value >> 1;
			case ColourSteps::k48:
				return GetTables().nearestOf48[value];
			}
		}

		u8 FromStep(ColourSteps steps, u8 step)
		{
			switch (steps)
			{
			case ColourSteps::k256:
				return step;
			case ColourSteps::k128:
				return u8(step << 1 | step >> 6);
			case ColourSteps::k48:
				return GetTables().valueOf48[step];
			}
		}

		// What a block becomes: two end colours (red, green, blue, alpha), and for each pixel how far it lies from the
		// first to the second.
		struct Content
		{
			int weightSteps; // 4, or 3 for the DXT1 block with a middle colour
			u8 ends[2][4];
			u8 weights[kPixels];
			bool hasAlphaWeights; // else the alpha goes with the colours
			u8 alphaWeights[kPixels];
		};

		ColourSteps ChooseColourSteps(const Content& content)
		{
			if (!content.hasAlphaWeights)
			{
				return ColourSteps::k256;
			}
			return content.weightSteps == 4 ? ColourSteps::k48 : ColourSteps::k128;
		}

		void SetEnds(Content& content, const dxt::Colours& colours)
		{
			for (int end = 0; end < 2; ++end)
			{
				const dxt::Colour colour = colours.ends[end];
				const u8 values[4] = {colour.red, colour.green, colour.blue, 255};
				memcpy(content.ends[end], values, 4);
			}
		}

		int SumOfColour(ColourSteps steps, const u8* end)
		{
			return FromStep(steps, end[0]) + FromStep(steps, end[1]) + FromStep(steps, end[2]);
		}

		// ASTC takes the colours for something else when the second is darker than the first.
		void PutDarkerFirst(ColourSteps steps, u8 ends[2][4], Content& content)
		{
			if (SumOfColour(steps, ends[1]) >= SumOfColour(steps, ends[0]))
			{
				return;
			}
			const int channels = content.hasAlphaWeights ? 3 : 4;
			for (int channel = 0; channel < channels; ++channel)
			{
				std::swap(ends[0][channel], ends[1][channel]);
			}
			for (u8& weight : content.weights)
			{
				weight = u8(content.weightSteps - 1 - weight);
			}
		}

		void PutEnds(Block& block, ColourSteps steps, const u8 ends[2][4])
		{
			u8 values[8];
			for (int channel = 0; channel < 4; ++channel)
			{
				values[2 * channel] = ends[0][channel];
				values[2 * channel + 1] = ends[1][channel];
			}
			if (steps == ColourSteps::k48)
			{
				PutWithTrits(values, 8, 4, [&](u32 value, int count) { block.PutColour(value, count); });
				return;
			}
			for (const u8 value : values)
			{
				block.PutColour(value, steps == ColourSteps::k128 ? 7 : 8);
			}
		}

		void PutWeights(Block& block, const Content& content)
		{
			u8 weights[2 * kPixels];
			int count = 0;
			for (int i = 0; i < kPixels; ++i)
			{
				weights[count++] = content.weights[i];
				if (content.hasAlphaWeights)
				{
					weights[count++] = content.alphaWeights[i];
				}
			}
			if (content.weightSteps == 3)
			{
				PutWithTrits(weights, count, 0, [&](u32 value, int bits) { block.PutWeight(value, bits); });
			}
			else
			{
				for (int i = 0; i < count; ++i)
				{
					block.PutWeight(weights[i], 2);
				}
			}
			if (content.hasAlphaWeights)
			{
				block.PutAlphaChannel();
			}
		}

		void WriteBlock(Content& content, u8* out)
		{
			const ColourSteps steps = ChooseColourSteps(content);
			u8 ends[2][4];
			for (int end = 0; end < 2; ++end)
			{
				for (int channel = 0; channel < 4; ++channel)
				{
					ends[end][channel] = ToStep(steps, content.ends[end][channel]);
				}
			}
			PutDarkerFirst(steps, ends, content);

			Block block;
			const int mode = content.weightSteps == 4 ? kModeOfFourSteps : kModeOfThreeSteps;
			block.Put(kModeAt, mode | (content.hasAlphaWeights ? kModeWithAlphaWeights : 0), 11);
			block.Put(kColourKindAt, kTwoRgbaColours, 4);
			PutEnds(block, steps, ends);
			PutWeights(block, content);
			block.Write(out);
		}

		// The DXT1 block with one colour halfway, and one that is clear and black.
		void FromDxt1WithClear(const dxt::Colours& colours, Content& content)
		{
			static const u8 kWeights[4] = {0, 2, 1, 0};
			const auto sum = [](dxt::Colour colour)
			{
				return colour.red + colour.green + colour.blue;
			};
			const u8 darker = sum(colours.ends[0]) <= sum(colours.ends[1]) ? 0 : 2; // the nearest to black there is
			content.weightSteps = 3;
			for (int i = 0; i < kPixels; ++i)
			{
				const int choice = colours.Choice(i);
				const bool isClear = choice == 3;
				content.weights[i] = isClear ? darker : kWeights[choice];
				content.alphaWeights[i] = isClear ? 0 : 2;
				content.hasAlphaWeights |= isClear;
			}
			if (content.hasAlphaWeights)
			{
				content.ends[0][3] = 0;
			}
		}

		void SetAlphas(const u8 alphas[kPixels], Content& content)
		{
			const int least = *std::min_element(alphas, alphas + kPixels);
			const int most = *std::max_element(alphas, alphas + kPixels);
			const int range = most - least;
			if (range < 3)
			{
				content.ends[0][3] = content.ends[1][3] = u8((least + most + 1) / 2);
				return;
			}
			content.hasAlphaWeights = true;
			content.ends[0][3] = u8(least);
			content.ends[1][3] = u8(most);
			for (int i = 0; i < kPixels; ++i)
			{
				content.alphaWeights[i] = u8(((alphas[i] - least) * 6 + range) / (2 * range)); // rounded, 0 to 3
			}
		}
	} // namespace

	int LeastAlpha(const uint8_t* block)
	{
		const auto get = [block](int at, int count)
		{
			int value = 0;
			for (int i = 0; i < count; ++i)
			{
				value |= (block[(at + i) >> 3] >> ((at + i) & 7) & 1) << i;
			}
			return value;
		};
		// (the alphas are the last two of the eight values of the end colours: PutEnds)
		const int mode = get(kModeAt, 11), weights = mode & ~kModeWithAlphaWeights;
		if ((weights != kModeOfFourSteps && weights != kModeOfThreeSteps) || get(11, 2) || get(kColourKindAt, 4) != kTwoRgbaColours)
		{
			return 0; // (not one of these)
		}
		if (!(mode & kModeWithAlphaWeights))
		{
			return std::min(get(kColoursAt + 6 * 8, 8), get(kColoursAt + 7 * 8, 8));
		}
		if (weights == kModeOfThreeSteps)
		{
			return 0; // (a DXT1 block with a clear pixel)
		}
		// Values 5 to 7 are the second group of PutWithTrits: 4 bits of each, and after those 2, 2 and 1 of the digits.
		const int second = kColoursAt + 5 * 4 + 8;
		int digits[5];
		UnpackTrits(get(second + 4, 2) | get(second + 10, 2) << 2 | get(second + 16, 1) << 4, digits);
		const int first = digits[1] << 4 | get(second + 6, 4), last = digits[2] << 4 | get(second + 12, 4);
		return std::min(GetTables().valueOf48[first], GetTables().valueOf48[last]);
	}

	void FromDxt(dxt::Kind kind, const uint8_t* block, uint8_t* out)
	{
		const dxt::Colours colours = dxt::ReadColours(kind, block);
		Content content = {};
		SetEnds(content, colours);
		if (kind == dxt::Kind::kDxt1 && !colours.isFirstLarger)
		{
			FromDxt1WithClear(colours, content);
			WriteBlock(content, out);
			return;
		}
		static const u8 kWeights[4] = {0, 3, 1, 2};
		content.weightSteps = 4;
		for (int i = 0; i < kPixels; ++i)
		{
			content.weights[i] = kWeights[colours.Choice(i)];
		}
		if (kind != dxt::Kind::kDxt1)
		{
			u8 alphas[kPixels];
			dxt::ReadAlphas(kind, block, alphas);
			SetAlphas(alphas, content);
		}
		WriteBlock(content, out);
	}
} // namespace astc
