#include "letters.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace menu
{
	namespace
	{
		uint64_t PairKey(char32_t first, char32_t second)
		{
			return uint64_t(first) << 32 | second;
		}

		void AddUtf8(std::string& to, char32_t letter)
		{
			if (letter < 0x80)
			{
				to += char(letter);
			}
			else if (letter < 0x800)
			{
				to += {char(0xC0 | letter >> 6), char(0x80 | (letter & 63))};
			}
			else if (letter < 0x10000)
			{
				to += {char(0xE0 | letter >> 12), char(0x80 | (letter >> 6 & 63)), char(0x80 | (letter & 63))};
			}
			else
			{
				to += {char(0xF0 | letter >> 18), char(0x80 | (letter >> 12 & 63)), char(0x80 | (letter >> 6 & 63)),
					char(0x80 | (letter & 63))};
			}
		}
	} // namespace

	std::u32string LettersOf(const std::string& utf8)
	{
		std::u32string letters;
		for (size_t at = 0; at < utf8.size();)
		{
			const auto next = [&]
			{
				return at < utf8.size() ? char32_t(uint8_t(utf8[at++])) & 63 : 0;
			};
			const char32_t first = uint8_t(utf8[at++]);
			if (first < 0x80)
			{
				letters += first;
			}
			else if (first < 0xE0)
			{
				letters += (first & 31) << 6 | next();
			}
			else if (first < 0xF0)
			{
				const char32_t second = next();
				letters += (first & 15) << 12 | second << 6 | next();
			}
			else
			{
				const char32_t second = next(), third = next();
				letters += (first & 7) << 18 | second << 12 | third << 6 | next();
			}
		}
		return letters;
	}

	// Of the languages that the start screen has.
	std::string Capitals(const std::string& utf8)
	{
		std::string result;
		for (const char32_t letter : LettersOf(utf8))
		{
			const bool isSmall =
				(letter >= 'a' && letter <= 'z') || (letter >= 0xE0 && letter <= 0xFE && letter != 0xF7);
			if (letter == 0xDF) // the German one, which has no capital
			{
				result += "SS";
				continue;
			}
			AddUtf8(result, isSmall ? letter - 32 : letter);
		}
		return result;
	}

	namespace
	{
		constexpr CGFloat kFontSize = 100;
	}

	Letters::Letters(bool isBold)
		: m_font(CTFontCreateWithName(isBold ? CFSTR("HelveticaNeue-CondensedBold") : CFSTR("HelveticaNeue"), kFontSize, nullptr))
	{
		m_capital = float(CTFontGetCapHeight(m_font));
	}

	Letters::~Letters()
	{
		if (m_font)
		{
			CFRelease(m_font);
		}
	}

	CTLineRef Letters::LineOf(const std::string& text) const
	{
		const CFStringRef string = CFStringCreateWithCString(nullptr, text.c_str(), kCFStringEncodingUTF8);
		const void* names[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
		const void* values[] = {m_font, kCFBooleanTrue};
		const CFDictionaryRef look = CFDictionaryCreate(
			nullptr, names, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		const CFAttributedStringRef drawn = CFAttributedStringCreate(nullptr, string, look);
		const CTLineRef line = CTLineCreateWithAttributedString(drawn);
		CFRelease(drawn);
		CFRelease(look);
		CFRelease(string);
		return line;
	}

	Letters::Letters(const std::string& folder, const std::string& name)
		: m_page(std::make_unique<Picture>(folder + "/" + name + ".png"))
	{
		std::ifstream list(folder + "/" + name + ".txt");
		for (std::string line; std::getline(list, line);)
		{
			std::istringstream words(line);
			std::string kind;
			uint32_t first = 0;
			words >> kind >> first;
			if (kind == "g")
			{
				Glyph glyph = {};
				words >> glyph.x >> glyph.y >> glyph.width >> glyph.height >> glyph.left >> glyph.up >> glyph.step;
				m_glyphs[first] = glyph;
			}
			else if (kind == "k")
			{
				uint32_t second = 0;
				int step = 0;
				words >> second >> step;
				m_pairs[PairKey(first, second)] = step;
			}
		}
		if (!m_glyphs.count('H') || !m_glyphs.count('?'))
		{
			throw std::runtime_error("no letters in " + name + ".txt");
		}
		m_capital = float(m_glyphs['H'].height);
	}

	const Letters::Glyph& Letters::GlyphOf(char32_t letter) const
	{
		const auto found = m_glyphs.find(letter);
		return found != m_glyphs.end() ? found->second : m_glyphs.at('?');
	}

	int Letters::PairStep(char32_t first, char32_t second) const
	{
		const auto found = m_pairs.find(PairKey(first, second));
		return found != m_pairs.end() ? found->second : 0;
	}

	float Letters::Width(const std::string& text, float high) const
	{
		if (m_font)
		{
			const CTLineRef line = LineOf(text);
			const double wide = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
			CFRelease(line);
			return float(wide) * high / m_capital;
		}
		int width = 0;
		char32_t before = 0;
		for (const char32_t letter : LettersOf(text))
		{
			width += GlyphOf(letter).step + PairStep(before, letter);
			before = letter;
		}
		return float(width) * high / m_capital;
	}

	void Letters::Draw(
		Canvas& canvas, const std::string& text, float x, float y, float high, Align align, Colour colour) const
	{
		const float scale = high / m_capital;
		x -= align == Align::kFrom ? 0 : Width(text, high) * (align == Align::kRound ? .5f : 1);
		if (m_font)
		{
			const CTLineRef line = LineOf(text);
			canvas.DrawText(line, x, y, scale, colour);
			CFRelease(line);
			return;
		}
		char32_t before = 0;
		for (const char32_t letter : LettersOf(text))
		{
			const Glyph& glyph = GlyphOf(letter);
			x += float(PairStep(before, letter)) * scale;
			before = letter;
			if (glyph.width > 0 && glyph.height > 0)
			{
				const Box from = {
					float(glyph.x), float(glyph.y), float(glyph.x + glyph.width), float(glyph.y + glyph.height)};
				const float left = x + float(glyph.left) * scale, top = y - float(glyph.up) * scale;
				canvas.Draw(
					*m_page, from, {left, top, left + from.Width() * scale, top + from.Height() * scale}, colour, true);
			}
			x += float(glyph.step) * scale;
		}
	}

	void Letters::DrawFitted(Canvas& canvas, const std::string& text, float x, float y, float high, float room,
		Align align, Colour colour) const
	{
		const float width = Width(text, high);
		Draw(canvas, text, x, y, width > room ? high * room / width : high, align, colour);
	}

	std::vector<std::string> Letters::Lines(const std::string& text, float room, float high) const
	{
		std::vector<std::string> lines;
		std::istringstream paragraphs(text);
		for (std::string paragraph; std::getline(paragraphs, paragraph);)
		{
			std::string line;
			std::istringstream words(paragraph);
			for (std::string word; words >> word;)
			{
				const std::string longer = line.empty() ? word : line + " " + word;
				if (!line.empty() && Width(longer, high) > room)
				{
					lines.push_back(line);
					line = word;
				}
				else
				{
					line = longer;
				}
			}
			lines.push_back(line);
		}
		return lines;
	}

	void Letters::DrawWrapped(Canvas& canvas, const std::string& text, float x, float y, float room, float high,
		float lineHeight, Align align, Colour colour) const
	{
		for (const std::string& line : Lines(text, room, high))
		{
			Draw(canvas, line, x, y, high, align, colour);
			y += lineHeight;
		}
	}

	float Letters::HeightWrapped(const std::string& text, float room, float high, float lineHeight) const
	{
		return float(Lines(text, room, high).size()) * lineHeight;
	}

	std::vector<std::string> Letters::FirstLines(const std::string& text, float room, float high, size_t most) const
	{
		std::vector<std::string> lines = Lines(text, room, high);
		if (lines.size() <= most)
		{
			return lines;
		}
		lines.resize(most);
		std::string& last = lines.back();
		for (size_t space; Width(last + "...", high) > room && (space = last.rfind(' ')) != std::string::npos;)
		{
			last.resize(space);
		}
		last += "...";
		return lines;
	}

	namespace
	{
		// The same letter without its signs, such as an e for one with an accent; or itself.
		char32_t PlainOf(char32_t letter)
		{
			std::string text;
			AddUtf8(text, letter);
			const CFMutableStringRef parts = CFStringCreateMutable(nullptr, 0);
			CFStringAppendCString(parts, text.c_str(), kCFStringEncodingUTF8);
			CFStringNormalize(parts, kCFStringNormalizationFormKD);
			const char32_t first = CFStringGetLength(parts) ? CFStringGetCharacterAtIndex(parts, 0) : letter;
			CFRelease(parts);
			return first;
		}
	} // namespace

	std::string Letters::Known(const std::string& text) const
	{
		if (m_font)
		{
			return text;
		}
		static const std::map<char32_t, std::string> s_alike = {{0x2018, "'"}, {0x2019, "'"}, {0x201C, "\""}, {0x201D, "\""},
			{0x2013, "-"}, {0x2014, "-"}, {0x2022, "-"}, {0x2026, "..."}, {'\r', ""}};
		std::string known;
		for (const char32_t letter : LettersOf(text))
		{
			const auto alike = s_alike.find(letter);
			const char32_t plain = alike != s_alike.end() || m_glyphs.count(letter) ? letter : PlainOf(letter);
			if (alike != s_alike.end())
			{
				known += alike->second;
			}
			else if (letter == '\n' || m_glyphs.count(plain))
			{
				AddUtf8(known, letter == '\n' ? letter : plain);
			}
		}
		const size_t first = known.find_first_not_of(" \n"), last = known.find_last_not_of(" \n");
		return first == std::string::npos ? "" : known.substr(first, last - first + 1);
	}
} // namespace menu
