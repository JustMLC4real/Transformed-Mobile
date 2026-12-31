#include "letters.h"
#include <algorithm>
#include <functional>
#include <numeric>

namespace art
{
	namespace
	{
		const Id kBold = 0x9c35edd5, kDin = 0xae7e8f6d; // the Windows version's
		const int kPageWidth = 1000;

		size_t NumberOf(const Font& font, uint16_t letter)
		{
			for (size_t i = 0; i < font.glyphs.size(); ++i)
			{
				if (font.glyphs[i].letter == letter)
				{
					return i;
				}
			}
			Fail("a letter is missing in the game's files");
		}

		// How many rows a letter takes, by the brightest pixel of each.
		int InkHeight(int rows, const std::function<double(int)>& brightest)
		{
			int first = -1, last = -1;
			for (int row = 0; row < rows; ++row)
			{
				if (brightest(row) > 127)
				{
					first = first < 0 ? row : first;
					last = row;
				}
			}
			if (first < 0)
			{
				Fail("a letter of the game is empty");
			}
			return last - first + 1;
		}

		int InkHeight(IosScene& scene, const Font& font, uint16_t letter)
		{
			const Glyph& glyph = font.glyphs[NumberOf(font, letter)];
			const Picture& picture = scene.PictureOf(glyph.picture);
			return InkHeight(glyph.height,
				[&](int row)
				{
					double most = 0;
					for (int x = 0; x < glyph.width; ++x)
					{
						if (glyph.x + x < picture.width && glyph.y + row < picture.height)
						{
							const double* const pixel = picture.At(glyph.x + x, glyph.y + row);
							most = std::max({most, pixel[0], pixel[1], pixel[2]});
						}
					}
					return most;
				});
		}

		int InkHeight(const Typeface& typeface, uint16_t letter)
		{
			const size_t number = NumberOf(typeface.font, letter);
			const Glyph& glyph = typeface.font.glyphs[number];
			const Typeface::Place place = typeface.places.at(int(number));
			return InkHeight(glyph.height,
				[&](int row)
				{
					double most = 0;
					for (int x = 0; x < glyph.width; ++x)
					{
						most = std::max(most, typeface.page.At(place.x + x, place.y + row)[3]);
					}
					return most;
				});
		}

		int WidthOf(const Font& font, const char* text)
		{
			int width = 0;
			for (; *text; ++text)
			{
				width += font.glyphs[NumberOf(font, uint8_t(*text))].step;
			}
			return width;
		}

		// How white a pixel of a letter is: without the shade and the shadow that the Windows version's have.
		double Whiteness(const uint8_t* pixel)
		{
			const double brightest = std::max({pixel[0], pixel[1], pixel[2]});
			return pixel[3] * std::max(0.0, std::min(1.0, (brightest - 90) / 110));
		}
	} // namespace

	Typeface::Typeface(PcScene& scene, Id name) : font(FindFont(scene.fonts, name))
	{
		const std::vector<Glyph>& glyphs = font.glyphs;
		std::vector<int> highestFirst(glyphs.size());
		std::iota(highestFirst.begin(), highestFirst.end(), 0);
		std::stable_sort(highestFirst.begin(), highestFirst.end(),
			[&](int a, int b) { return glyphs[a].height > glyphs[b].height; });
		int x = 0, y = 0, highest = 0;
		for (int number : highestFirst)
		{
			const Glyph& glyph = glyphs[number];
			if (!glyph.isShown || glyph.width <= 0)
			{
				continue;
			}
			if (x + glyph.width + 2 > kPageWidth)
			{
				x = 0;
				y += highest + 2;
				highest = 0;
			}
			places[number] = {x, y};
			x += glyph.width + 2;
			highest = std::max(highest, glyph.height);
		}

		page = Picture(kPageWidth, y + highest);
		for (const auto& entry : places)
		{
			const Glyph& glyph = glyphs[entry.first];
			Cut cut;
			const Sheet& sheet = scene.SheetWith(glyph.picture, cut);
			const int width = std::min(glyph.width, cut.Width() - glyph.x),
					  height = std::min(glyph.height, cut.Height() - glyph.y);
			for (int row = 0; row < height; ++row)
			{
				for (int column = 0; column < width; ++column)
				{
					const uint8_t* const from = sheet.At(cut.left + glyph.x + column, cut.top + glyph.y + row);
					std::fill_n(page.At(entry.second.x + column, entry.second.y + row), 4, Whiteness(from));
				}
			}
		}
	}

	Letters::Letters(PcScene& hudElements) : bold(hudElements, kBold), din(hudElements, kDin) {}

	bool Letters::IsDin(Id iosFont)
	{
		static const Id kRaceScreen[] = {0x6eee69ce, 0x6dd67d9c}, kPauseMenu[] = {0x4002a581, 0xc248b6b9, 0xd0f78c6b};
		return std::count(std::begin(kRaceScreen), std::end(kRaceScreen), iosFont) ||
			   std::count(std::begin(kPauseMenu), std::end(kPauseMenu), iosFont);
	}

	Scale ScaleLike(IosScene& scene, const Font& iosFont, const Typeface& typeface)
	{
		const double kSceneHeight = 768;
		const bool hasL = std::any_of(
			iosFont.glyphs.begin(), iosFont.glyphs.end(), [](const Glyph& glyph) { return glyph.letter == 'L'; });
		const char* const text = hasL ? "LAP 2ND" : "TAP TO"; // (some fonts have only the letters of their texts)
		Scale scale;
		scale.down = double(InkHeight(scene, iosFont, *text)) / InkHeight(typeface, *text) / kSceneHeight;
		scale.across = double(WidthOf(iosFont, text)) / WidthOf(typeface.font, text) / kSceneHeight;
		scale.across = std::min(std::max(scale.across, scale.down * .94), scale.down * 1.06);
		return scale;
	}

	uint32_t AddFont(
		LinkedData& to, Id name, const Typeface& typeface, Id pageName, int lineHeight, double scaleX, double scaleY)
	{
		const Font& font = typeface.font;
		Bytes glyphs;
		for (size_t i = 0; i < font.glyphs.size(); ++i)
		{
			const Glyph& glyph = font.glyphs[i];
			const auto place = typeface.places.find(int(i));
			const bool isShown = place != typeface.places.end();
			AddU32(glyphs, isShown ? pageName : 0);
			AddU32(glyphs, uint32_t(isShown ? place->second.x : 0));
			AddU32(glyphs, uint32_t(isShown ? place->second.y : 0));
			AddU32(glyphs, uint32_t(glyph.width));
			AddU32(glyphs, uint32_t(glyph.height));
			for (int value : {glyph.quadWidth, glyph.quadHeight, int(glyph.letter), glyph.left, glyph.step, glyph.up,
					 int(isShown), 0})
			{
				AddI16(glyphs, value);
			}
		}
		const uint32_t displacements = to.Add(ListOf(font.displacements));
		const uint32_t glyphList = to.Add(glyphs);

		Bytes record;
		AddU32(record, name);
		AddI16(record, int(font.glyphs.size()));
		AddI16(record, int(font.pairDisplacements.size()));
		record.resize(record.size() + 16); // four addresses
		AddU32(record, font.unknownLetter);
		AddU32(record, uint32_t(lineHeight));
		AddFloat(record, scaleX);
		AddFloat(record, scaleY);
		const uint32_t place = to.Add(record);
		to.Link(place + 8, displacements);
		to.Link(place + 16, glyphList);
		if (!font.pairDisplacements.empty())
		{
			to.Link(place + 12, to.Add(ListOf(font.pairDisplacements)));
			to.Link(place + 20, to.Add(ListOf(font.pairs)));
		}
		return place;
	}
} // namespace art
