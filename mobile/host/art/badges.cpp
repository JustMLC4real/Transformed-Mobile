// The badge that says how many shots an item has left, "x2" to "x9".
//
// The iOS version's own pictures are 30 x 22 pixels: a blue disc with a white edge and a white number. Here they are
// eight times as large, with the numbers out of the Windows version's files, which are the same ones.
#include "art.h"
#include <algorithm>
#include <climits>
#include <cmath>

namespace art
{
	namespace
	{
		const Id kNumbers[] = {
			0x452f2a61, 0x51290439, 0x5eddfa73, 0xf7e2f11c, 0x37f4c378, 0x8f2b810e, 0x61b2ccc4, 0x7c3ef963};
		const Id kFirstBadge = 0x70550702; // the name of "x2"; the others follow (TouchLayout.h)

		const int kScale = 8;
		const double kMiddleX = 15, kMiddleY = 11; // of the disc, in pixels of iOS's picture, as the next ones
		const int kWidth = 30 * kScale, kHeight = 22 * kScale;
		const double kEdgeRadius = 10.9, kFillRadius = 8.75; // how far the white edge and the blue go
		const double kNumberWidth = 13.8, kNumberMiddle = 11.4;
		const double kEdgeColour[4] = {240, 242, 243, 243}; // both already multiplied by their opacity
		const double kFillColour[4] = {23, 51, 78, 212};

		// How much of a pixel lies within a distance of the middle: 3 x 3 places in it are looked at.
		double DiscShare(int x, int y, double radius)
		{
			int inside = 0;
			for (int i = 0; i < 9; ++i)
			{
				const double across = (x * 3 + i % 3 + .5) / 3 / kScale - kMiddleX;
				const double down = (y * 3 + i / 3 + .5) / 3 / kScale - kMiddleY;
				inside += std::hypot(across, down) < radius;
			}
			return inside / 9.;
		}

		// Where the white of the number lies in its picture.
		struct Extent
		{
			int left = INT_MAX, top = INT_MAX, right = 0, bottom = 0;

			explicit Extent(const Picture& number)
			{
				for (int y = 0; y < number.height; ++y)
				{
					for (int x = 0; x < number.width; ++x)
					{
						const double* const pixel = number.At(x, y);
						if (pixel[3] > 128 && pixel[0] > 120)
						{
							left = std::min(left, x);
							right = std::max(right, x + 1);
							top = std::min(top, y);
							bottom = std::max(bottom, y + 1);
						}
					}
				}
				if (right == 0)
				{
					Fail("a number is missing in the game's files");
				}
			}
		};

		// The colour between four pixels; nothing beside the picture.
		std::array<double, 4> ColourAt(const Picture& from, double x, double y)
		{
			std::array<double, 4> colour = {};
			if (!(x > 0 && x < from.width - 1 && y > 0 && y < from.height - 1))
			{
				return colour;
			}
			x = std::min(x, from.width - 1.01);
			y = std::min(y, from.height - 1.01);
			const int column = int(x), row = int(y);
			const double right = x - column, down = y - row;
			for (int c = 0; c < 4; ++c)
			{
				const double above = from.At(column, row)[c] * (1 - right) + from.At(column + 1, row)[c] * right;
				const double below =
					from.At(column, row + 1)[c] * (1 - right) + from.At(column + 1, row + 1)[c] * right;
				colour[c] = above * (1 - down) + below * down;
			}
			return colour;
		}

		Picture MakeBadge(const Picture& number)
		{
			const Extent extent(number);
			const double step =
				(extent.right - extent.left) / (kNumberWidth * kScale); // in the number's picture, for a pixel here
			Picture badge(kWidth, kHeight);
			for (int y = 0; y < kHeight; ++y)
			{
				for (int x = 0; x < kWidth; ++x)
				{
					const double disc = DiscShare(x, y, kEdgeRadius), fill = DiscShare(x, y, kFillRadius);
					const std::array<double, 4> white =
						ColourAt(number, (x + .5 - kMiddleX * kScale) * step + (extent.left + extent.right) / 2. - .5,
							(y + .5 - kNumberMiddle * kScale) * step + (extent.top + extent.bottom) / 2. - .5);
					double* const to = badge.At(x, y);
					for (int c = 0; c < 4; ++c)
					{
						const double behind = (disc - fill) * kEdgeColour[c] + fill * kFillColour[c];
						to[c] = behind * (1 - white[3] / 255) + white[c];
					}
				}
			}
			return badge;
		}
	} // namespace

	void AddBadges(PcScene& hudElements, std::vector<OwnedPicture>& pictures)
	{
		Id name = kFirstBadge;
		for (Id number : kNumbers)
		{
			pictures.push_back({name++, MakeBadge(hudElements.PictureOf(number))});
		}
	}
} // namespace art
