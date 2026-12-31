#include "dxt.h"
#include <cstring>

namespace dxt
{
	namespace
	{
		// 5 or 6 bits as 8, so that all ones stay all ones.
		uint8_t Widen(int value, int bits)
		{
			return uint8_t(value << (8 - bits) | value >> (2 * bits - 8));
		}

		Colour FromR5G6B5(int colour)
		{
			return {Widen(colour >> 11, 5), Widen(colour >> 5 & 63, 6), Widen(colour & 31, 5)};
		}

		uint32_t ToA8R8G8B8(int alpha, Colour colour)
		{
			return uint32_t(alpha) << 24 | colour.red << 16 | colour.green << 8 | colour.blue;
		}

		uint8_t AThirdFurther(int from, int to)
		{
			return uint8_t((2 * from + to + 1) / 3);
		}

		uint8_t Halfway(int one, int other)
		{
			return uint8_t((one + other) / 2);
		}

		Colour Mix(uint8_t (*mix)(int, int), Colour from, Colour to)
		{
			return {mix(from.red, to.red), mix(from.green, to.green), mix(from.blue, to.blue)};
		}

		// The values that a DXT5 block's pixels choose from: its two ends, and those between them.
		void MakeAlphaSteps(int first, int second, uint8_t steps[8])
		{
			steps[0] = uint8_t(first);
			steps[1] = uint8_t(second);
			const bool hasSixBetween = first > second;
			const int parts = hasSixBetween ? 7 : 5;
			for (int i = 1; i < parts; ++i)
			{
				steps[i + 1] = uint8_t(((parts - i) * first + i * second + parts / 2) / parts);
			}
			if (!hasSixBetween)
			{
				steps[6] = 0;
				steps[7] = 255;
			}
		}
	} // namespace

	Colours ReadColours(Kind kind, const uint8_t* block)
	{
		const uint8_t* const part = kind == Kind::kDxt1 ? block : block + 8;
		const int first = part[0] | part[1] << 8, second = part[2] | part[3] << 8;
		Colours colours = {{FromR5G6B5(first), FromR5G6B5(second)}, first > second, 0};
		memcpy(&colours.choices, part + 4, 4);
		return colours;
	}

	void ReadAlphas(Kind kind, const uint8_t* block, uint8_t alphas[kBlockPixels])
	{
		if (kind == Kind::kDxt3)
		{
			uint64_t bits;
			memcpy(&bits, block, 8);
			for (int i = 0; i < kBlockPixels; ++i)
			{
				alphas[i] = uint8_t((bits >> (4 * i) & 15) * 17);
			}
			return;
		}
		uint8_t steps[8];
		MakeAlphaSteps(block[0], block[1], steps);
		uint64_t choices = 0;
		memcpy(&choices, block + 2, 6);
		for (int i = 0; i < kBlockPixels; ++i)
		{
			alphas[i] = steps[choices >> (3 * i) & 7];
		}
	}

	void Unpack(Kind kind, const uint8_t* block, uint32_t pixels[kBlockPixels])
	{
		const Colours colours = ReadColours(kind, block);
		const Colour first = colours.ends[0], second = colours.ends[1];
		uint32_t palette[4] = {ToA8R8G8B8(255, first), ToA8R8G8B8(255, second)};
		if (kind != Kind::kDxt1 || colours.isFirstLarger)
		{
			palette[2] = ToA8R8G8B8(255, Mix(AThirdFurther, first, second));
			palette[3] = ToA8R8G8B8(255, Mix(AThirdFurther, second, first));
		}
		else
		{
			palette[2] = ToA8R8G8B8(255, Mix(Halfway, first, second));
			palette[3] = 0; // clear
		}
		for (int i = 0; i < kBlockPixels; ++i)
		{
			pixels[i] = palette[colours.Choice(i)];
		}
		if (kind == Kind::kDxt1)
		{
			return;
		}
		uint8_t alphas[kBlockPixels];
		ReadAlphas(kind, block, alphas);
		for (int i = 0; i < kBlockPixels; ++i)
		{
			pixels[i] = (pixels[i] & 0xFFFFFF) | uint32_t(alphas[i]) << 24;
		}
	}
} // namespace dxt
