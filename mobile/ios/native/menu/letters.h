// The game's own letters: a picture with all of them, and a list that says where each is (SaveLetters in
// host/art/start_screen.cpp makes both). Until the player's files are there, those of the device. A text's size is told by the
// height of its capitals.
#pragma once
#include "canvas.h"
#include <unordered_map>

namespace menu
{
	enum class Align
	{
		kFrom, // x is where it begins
		kRound,
		kUpTo
	};

	class Letters
	{
	public:
		// folder/name.png and folder/name.txt.
		Letters(const std::string& folder, const std::string& name);
		explicit Letters(bool isBold); // the device's own
		~Letters();
		Letters(const Letters&) = delete;

		float Width(const std::string& text, float high) const;
		// The capitals stand on y.
		void Draw(
			Canvas& canvas, const std::string& text, float x, float y, float high, Align align, Colour colour) const;
		// Made smaller where it would not fit.
		void DrawFitted(Canvas& canvas, const std::string& text, float x, float y, float high, float room, Align align,
			Colour colour) const;
		// On several lines, at most as wide as the room; \n begins another one.
		void DrawWrapped(Canvas& canvas, const std::string& text, float x, float y, float room, float high,
			float lineHeight, Align align, Colour colour) const;
		float HeightWrapped(const std::string& text, float room, float high, float lineHeight) const;
		// The first lines of a text that is so wide; when there is more, the last one ends in dots.
		std::vector<std::string> FirstLines(const std::string& text, float room, float high, size_t most) const;
		// A text of somebody else with only letters that are there: others as the nearest one, or left out.
		std::string Known(const std::string& text) const;

	private:
		std::vector<std::string> Lines(const std::string& text, float room, float high) const;

		// Where a letter is in the picture, and how it stands on its line.
		struct Glyph
		{
			int x, y, width, height, left, up, step;
		};

		const Glyph& GlyphOf(char32_t letter) const;
		int PairStep(char32_t first, char32_t second) const;

		CTLineRef LineOf(const std::string& text) const; // in the device's letters

		std::unique_ptr<Picture> m_page;
		CTFontRef const m_font = nullptr; // nullptr: the game's own letters
		std::unordered_map<char32_t, Glyph> m_glyphs;
		std::unordered_map<uint64_t, int> m_pairs; // how much two letters next to each other move
		float m_capital = 1;                       // how high a capital is in the picture
	};

	std::u32string LettersOf(const std::string& utf8);
	std::string Capitals(const std::string& utf8);
} // namespace menu
