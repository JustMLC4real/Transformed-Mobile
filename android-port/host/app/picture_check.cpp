#include "picture_check.h"
#include "run.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace
{
	const int kColours = 3;

	// 0 blue, 1 green, 2 red.
	int Part(u32 pixel, int colour)
	{
		return int(pixel >> (8 * colour)) & 0xff;
	}

	int Difference(u32 one, u32 other)
	{
		int most = 0;
		for (int colour = 0; colour < kColours; ++colour)
		{
			most = std::max(most, std::abs(Part(one, colour) - Part(other, colour)));
		}
		return most;
	}
} // namespace

double ShareOfOneColour(const SmallPicture& picture)
{
	const int kSame = 6; // of 255
	SmallPicture sorted = picture;
	double same = 0;
	for (u32& pixel : sorted)
	{
		pixel &= 0xffffff;
	}
	// (when most of it has one colour, the middle one has it, too)
	const auto middle = sorted.begin() + long(sorted.size() / 2);
	std::nth_element(sorted.begin(), middle, sorted.end());
	const u32 colour = *middle;
	for (u32 pixel : sorted)
	{
		same += Difference(pixel, colour) <= kSame;
	}
	return same / double(sorted.size());
}

double ShareThatFlickers(const std::vector<SmallPicture>& pictures)
{
	const int kSeen = 16; // of 255
	int flickering = 0;
	const size_t size = pictures.empty() ? 0 : pictures.front().size();
	for (size_t i = 0; i < size; ++i)
	{
		flickering += std::any_of(pictures.begin(), pictures.end(),
			[&](const SmallPicture& picture) { return Difference(picture[i], pictures.front()[i]) > kSeen; });
	}
	return size ? flickering / double(size) : 0;
}

RoughPicture Roughly(const SmallPicture& picture, float shape)
{
	const float kShape = 4.0f / 3;
	const float width = std::min(1.0f, kShape / shape) * kSmallWidth, left = (kSmallWidth - width) / 2;
	const auto x = [&](int column)
	{
		return int(std::lround(left + width * float(column) / RoughPicture::kAcross));
	};
	const auto y = [](int row)
	{
		return kSmallHeight * row / RoughPicture::kDown;
	};
	RoughPicture rough;
	for (int square = 0; square < RoughPicture::kAcross * RoughPicture::kDown; ++square)
	{
		const int column = square % RoughPicture::kAcross, row = square / RoughPicture::kAcross;
		int sums[kColours] = {}, count = 0;
		for (int line = y(row); line < y(row + 1); ++line)
		{
			for (int point = x(column); point < x(column + 1); ++point)
			{
				++count;
				for (int colour = 0; colour < kColours; ++colour)
				{
					sums[colour] += Part(picture[size_t(line * kSmallWidth + point)], colour);
				}
			}
		}
		for (int colour = 0; colour < kColours; ++colour)
		{
			rough.colours[square][colour] = u8(sums[kColours - 1 - colour] / std::max(count, 1));
		}
	}
	return rough;
}

std::string RoughPicture::Text() const
{
	std::string text;
	for (const u8(&square)[kColours] : colours)
	{
		for (u8 part : square)
		{
			char digits[3];
			snprintf(digits, sizeof digits, "%02x", part);
			text += digits;
		}
	}
	return text;
}

double ShareThatDiffers(const RoughPicture& picture, const char* expected)
{
	const int kOther = 40; // of 255
	const int kSquares = RoughPicture::kAcross * RoughPicture::kDown;
	int different = 0;
	for (int square = 0; square < kSquares; ++square)
	{
		int most = 0;
		for (int colour = 0; colour < kColours; ++colour)
		{
			const char* const digits = expected + (square * kColours + colour) * 2;
			const int wanted = int(strtol(std::string(digits, 2).c_str(), nullptr, 16));
			most = std::max(most, std::abs(wanted - picture.colours[square][colour]));
		}
		different += most > kOther;
	}
	return double(different) / kSquares;
}
