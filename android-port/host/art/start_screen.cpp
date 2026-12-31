// The app's start screen, out of the game's own menus: pictures as .png and letters as a .png with a list of their
// places.
#include "art.h"
#include "packs.h"
#include <algorithm>
#include <cstdio>
#include <set>

namespace art
{
	namespace
	{
		struct Wanted
		{
			const char* file;
			Id picture;
		};

		const std::vector<Wanted> kMainMenu = {
			{"logo", 0xd60cd5ea},
			{"gear", 0xf68d755e},
			{"card", 0x1f83b825},
			{"globe", 0xbd91128f},
			{"clock", 0xd61a5084},
			{"flag", 0x8b6afcee},
			{"ribbon", 0x73ab7fda},
			{"medal0", 0x475b3fd5},
			{"medal1", 0x73f91d3a},
			{"medal2", 0xccebb2ad},
			{"medal3", 0xb90e2a8d},
			{"star", 0xfd404f79},
			{"tab", 0x67f914ce},
			{"tab_lit", 0x4034614c},
			{"tab_gloss", 0xc88ca39a},
			{"tab_frame", 0xa0488927},
			{"ball", 0x30359781},
			{"ball_lit", 0x2848959f},
			{"left", 0x3a4c1ca5},
			{"right", 0xf96317e4},
			{"mark", 0x4fccf415},
			{"mark_in", 0x9620401b},
		};
		const std::vector<Wanted> kSlotMachine = {
			{"slot", 0x9e5084e4},
			{"slot_title", 0x9bc5c18b},
			{"slot_bar", 0xa23275f5},
			{"slot_slit", 0x57bf72f1},
			{"coin", 0x40287b81},
			{"fruit1", 0x7d85101c},
			{"fruit2", 0x3249e662},
			{"fruit3", 0x7ed33ee9},
			{"fruit4", 0x5e3eec07},
			{"fruit5", 0x7eb72907},
			{"fruit6", 0x5e647c16},
			{"fruit7", 0xe3e9c731},
			{"fruit8", 0x5e2d4385},
		};
		const std::vector<Wanted> kWarnings = {
			{"bar", 0x605ec411},
			{"bar_lit", 0xd648fca5},
			{"bar_gloss", 0x292700b9},
			{"bar_frame", 0x8582db65},
			{"box", 0x9df136ab},
			{"box_lit", 0x0604d640},
			{"box_gloss", 0x46d54d6d},
			{"box_frame", 0xa5b6d47c},
			{"edge_square", 0xa0f4a7ab},
			{"edge_round", 0xfb3cf121},
			{"edge_side", 0xf32ccfcb},
			{"edge_low", 0xac31ee55},
			{"fill_round", 0x640100d6},
			{"stripes", 0xb4fd9616},
		};
		const std::vector<Wanted> kSharedParts = {
			{"save_back", 0xd497634d},
			{"save_ring", 0xde409f5a},
			{"save_star", 0x6998d7e2},
			{"save_disk", 0x55c1e69b},
			{"back_ball", 0x1cc872a5},
			{"ball_shine", 0x6fbeebcc},
			{"back_arrow", 0x052d29a7},
			{"line", 0xc8376cb6},
			{"line_lit", 0x9937748a},
			{"knob", 0x95b7de27},
			{"value", 0x799d3eca},
			{"value_gloss", 0x1c5cb5a3},
			{"scroll", 0xeff51a47},
			{"scroll_pill", 0x802d13c4},
			{"pad_front", 0xad924581},
			{"pad_top", 0xea0de0f8},
		};

		// The buttons of a controller, which are letters of one of the shared scene's fonts.
		const Id kPadFont = 0x9109ff04;

		struct PadButton
		{
			const char* file;
			uint16_t letter;
		};

		const std::vector<PadButton> kPadButtons = {
			{"pad_a", 0xf000},
			{"pad_b", 0xf001},
			{"pad_x", 0xf002},
			{"pad_y", 0xf003},
			{"pad_lb", 0xf004},
			{"pad_lt", 0xf005},
			{"pad_rb", 0xf006},
			{"pad_rt", 0xf007},
			{"pad_start", 0xf008},
			{"pad_back", 0xf00e},
		};

		const Id kDinFont = 0x5704cd65, kBoldFont = 0xfcab1844;

		void SavePart(const Sheet& sheet, const Cut& cut, const std::string& path)
		{
			Bytes pixels;
			for (int y = 0; y < cut.Height(); ++y)
			{
				Append(pixels, sheet.At(cut.left, cut.top + y), size_t(cut.Width()) * 4);
			}
			SavePng(path, cut.Width(), cut.Height(), 4, pixels);
		}

		void SavePictures(PcScene& scene, const std::vector<Wanted>& wanted, const std::string& out)
		{
			for (const Wanted& item : wanted)
			{
				Cut cut;
				const Sheet& sheet = scene.SheetWith(item.picture, cut);
				SavePart(sheet, cut, out + "/" + item.file + ".png");
			}
		}

		void SavePadButtons(PcScene& scene, const std::string& out)
		{
			const Font& font = FindFont(scene.fonts, kPadFont);
			for (const PadButton& button : kPadButtons)
			{
				const auto glyph = std::find_if(font.glyphs.begin(), font.glyphs.end(),
					[&](const Glyph& other) { return other.letter == button.letter; });
				if (glyph == font.glyphs.end())
				{
					Fail("a button of the controller is missing in the game's files");
				}
				Cut page;
				const Sheet& sheet = scene.SheetWith(glyph->picture, page);
				const Cut cut = {page.left + glyph->x, page.top + glyph->y, page.left + glyph->x + glyph->width,
					page.top + glyph->y + glyph->height};
				if (glyph->x < 0 || glyph->y < 0 || cut.right > page.right || cut.bottom > page.bottom)
				{
					Fail("a button of the controller is damaged in the game's files");
				}
				SavePart(sheet, cut, out + "/" + button.file + ".png");
			}
		}

		// The letters of the languages that the start screen has, and a few signs.
		bool IsUsed(uint16_t letter)
		{
			const uint16_t kEuro = 0x20ac, kTradeMark = 0x2122, kApostrophe = 0x2019, kDots = 0x2026;
			return letter < 0x180 || letter == kEuro || letter == kTradeMark || letter == kApostrophe ||
				   letter == kDots;
		}

		template <class... Values>
		void AddLine(Bytes& to, const char* format, Values... values)
		{
			char line[200];
			const int size = snprintf(line, sizeof(line), format, values...);
			to.insert(to.end(), line, line + size);
		}

		// path.png with the letters, and path.txt (Letters.java reads it):
		//   line <height of a line>
		//   g <letter> <x> <y> <width> <height> <left> <up> <step>     for each letter
		//   k <first letter> <second letter> <how much closer>         for each pair that stands closer together
		void SaveLetters(PcScene& scene, Id name, const std::string& path)
		{
			const int kWidth = 1024;
			const Font& font = FindFont(scene.fonts, name);
			std::vector<Glyph> glyphs;
			std::copy_if(font.glyphs.begin(), font.glyphs.end(), std::back_inserter(glyphs),
				[](const Glyph& glyph) { return IsUsed(glyph.letter); });
			std::stable_sort(
				glyphs.begin(), glyphs.end(), [](const Glyph& a, const Glyph& b) { return a.height > b.height; });

			struct Place
			{
				int x, y;
			};

			std::vector<Place> places;
			int x = 0, y = 0, highest = 0;
			for (const Glyph& glyph : glyphs)
			{
				if (x + glyph.width + 4 > kWidth)
				{
					x = 0;
					y += highest;
					highest = 0;
				}
				places.push_back({x + 2, y + 2});
				x += glyph.width + 4;
				highest = std::max(highest, glyph.height + 4);
			}

			const int height = y + highest;
			Bytes pixels(size_t(kWidth) * height * 4), list;
			AddLine(list, "line %d", font.lineHeight);
			std::set<uint32_t> there;
			for (size_t i = 0; i < glyphs.size(); ++i)
			{
				const Glyph& glyph = glyphs[i];
				there.insert(glyph.letter);
				AddLine(list, "\ng %d %d %d %d %d %d %d %d", glyph.letter, places[i].x, places[i].y, glyph.width,
					glyph.height, glyph.left, glyph.up, glyph.step);
				if (!glyph.width || !glyph.height || !glyph.isShown)
				{
					continue;
				}
				Cut cut;
				const Sheet& sheet = scene.SheetWith(glyph.picture, cut);
				if (glyph.x < 0 || glyph.y < 0 || glyph.x + glyph.width > cut.Width() ||
					glyph.y + glyph.height > cut.Height())
				{
					Fail("a letter of the PC version is damaged");
				}
				for (int row = 0; row < glyph.height; ++row)
				{
					const uint8_t* const from = sheet.At(cut.left + glyph.x, cut.top + glyph.y + row);
					std::copy_n(from, size_t(glyph.width) * 4,
						pixels.begin() + (size_t(places[i].y + row) * kWidth + places[i].x) * 4);
				}
			}
			for (size_t i = 0; i + 1 < font.pairs.size(); i += 2)
			{
				const uint32_t first = font.pairs[i] & 0xffff, second = font.pairs[i] >> 16;
				const int32_t closer = int32_t(font.pairs[i + 1]);
				if (closer && there.count(first) && there.count(second))
				{
					AddLine(list, "\nk %u %u %d", first, second, closer);
				}
			}
			SavePng(path + ".png", kWidth, height, 4, pixels);
			SaveFile(path + ".txt", list);
		}

		void SaveBackground(PcScene& scene, const std::string& path)
		{
			const Sheet& sheet = scene.SheetOf(1);
			Bytes pixels;
			for (size_t i = 0; i < sheet.pixels.size(); i += 4)
			{
				Append(pixels, &sheet.pixels[i], 3);
			}
			SavePng(path, sheet.width, sheet.height, 3, pixels);
		}
	} // namespace

	void MakeStartScreen(const std::string& data, const std::string& out)
	{
		const Bytes list = ReadFrontendList(data);
		{
			PcScene mainMenu(data, list, "newfe/mainfe_en");
			SavePictures(mainMenu, kMainMenu, out);
			SaveLetters(mainMenu, kDinFont, out + "/din");
		}
		{
			PcScene slotMachine(data, list, "fruitmachine/fruitmachine_en");
			SavePictures(slotMachine, kSlotMachine, out);
		}
		{
			PcScene warnings(data, list, "pop_ups/pop_ups_en");
			SavePictures(warnings, kWarnings, out);
		}
		{
			PcScene shared(data, list, "commonprojects/commonprojects_en");
			SavePictures(shared, kSharedParts, out);
			SavePadButtons(shared, out);
		}
		{
			PcScene raceScreen(data, list, "hud_elements/hud_elements_en");
			SaveLetters(raceScreen, kBoldFont, out + "/bold");
		}
		{
			PcScene loading(data, list, "loading_frontend/loading_frontend_en");
			SaveBackground(loading, out + "/back.png");
		}
	}
} // namespace art
