// The windows, buttons, tabs and arrows of the game's own menus, put together out of their pieces (MakeStartScreen in
// host/art) as the game does it: a filling, the gloss over it, and the glowing edge of what is chosen. The Android app
// has the same in Parts.java and MenuPainter.java. Everything is in units of a 720th of the screen's height.
//
// Before those pieces are made of the player's files there is a plain look that is like it, for the page with the files.
#pragma once
#include "letters.h"
#include <array>

namespace menu
{
	constexpr Colour kSoft = 0xFFB9DCF5, kGreen = 0xFF8DFFB0, kGold = 0xFFFFC42E, kCyan = 0xFF19D3FF;

	constexpr int kLevels = 5;
	constexpr float kWindowBand = 8; // how wide the dark band along a window's edge is

	class Parts
	{
	public:
		// folder: with what MakeStartScreen made. Throws std::runtime_error when something isn't there.
		explicit Parts(const std::string& folder);
		Parts(); // the plain look

		const bool isPlain;
		const Letters bold, din;

		void DrawBackground(Canvas& canvas, const Box& screen) const;
		void DrawClearBackground(Canvas& canvas, const Box& screen) const; // without the haze over it
		// room: a wider title is made smaller.
		void DrawHeading(
			Canvas& canvas, float left, const std::string& title, const std::string& about, float room = 1e9f) const;

		// A picture round x and y.
		void DrawPicture(Canvas& canvas, const std::string& name, float x, float y, float high, float shown = 1) const;
		const Picture& Find(const std::string& name) const;
		void DrawMedal(Canvas& canvas, int level, float x, float y, float high) const;
		void DrawBall(Canvas& canvas, float x, float y, float radius, bool isLit) const;
		void DrawGear(Canvas& canvas, float x, float y, float radius, bool isLit) const; // on a ball

		void DrawButton(Canvas& canvas, const Box& area, bool isLit, bool isDown = false) const;
		void DrawEdge(Canvas& canvas, const Box& area) const; // the glowing one, of what is chosen
		void DrawButtonWithText(Canvas& canvas, const Box& area, const std::string& text, float high, bool isLit) const;
		void DrawBackButton(Canvas& canvas, float x, float y, float radius, bool isLit) const;

		// Slanted on the left, round where its picture is, cut off on the right.
		void DrawTab(Canvas& canvas, const Box& area, const std::string& text, float textHeight, const std::string& picture,
			bool isLit) const;
		static float BesideTabName(float tabHeight); // how much of a tab's width isn't for its name

		void DrawWindow(Canvas& canvas, const Box& area, const std::string& title) const;
		void DrawWindow(Canvas& canvas, const Box& area) const; // without a title; not in the plain look
		// A picture that fills a place, with what does not fit left off; nullptr: it is not here yet.
		void DrawFilling(Canvas& canvas, const Picture* picture, const Box& place) const;
		void DrawPlate(Canvas& canvas, const std::string& text, float x, float y, float high, Colour colour) const; // over a picture
		void DrawValue(Canvas& canvas, const Box& area, const std::string& text) const;
		// To the left (way below 0) or to the right; faint when it goes no further.
		void DrawArrow(Canvas& canvas, float x, float y, int way, bool isPossible) const;
		// The game's slider: lit up to this part of it. y: its middle.
		void DrawSlider(Canvas& canvas, float left, float right, float y, float scale, float litPart) const;
		void DrawKnob(Canvas& canvas, float x, float y, float scale) const;
		void DrawThinEdge(Canvas& canvas, const Box& area, Colour colour) const;
		// scale: of its picture, which is 32 wide and 451 high. position: 0 is the top, 1 the end.
		void DrawScrollBar(Canvas& canvas, float left, float top, float scale, float position) const;

	private:
		void DrawPlainButton(Canvas& canvas, const Box& area, bool isLit, bool isDown) const;
		void DrawPlainEdge(Canvas& canvas, const Box& area) const;
		void DrawWindowFilling(Canvas& canvas, const Box& area) const;
		void DrawStripes(Canvas& canvas, const Box& area) const;
		void DrawPlainWindow(Canvas& canvas, const Box& area) const;
		void Whole(Canvas& canvas, const std::string& name, const Box& to, float shown = 1) const;
		void Stretch(Canvas& canvas, const std::string& name, float left, float top, float right, float scale,
			float leftEnd, float rightEnd, Colour colour = kWhite) const;
		void DrawButtonPart(Canvas& canvas, const Box& button, const std::string& part) const;
		void DrawCorners(
			Canvas& canvas, const std::string& name, float left, float top, float right, Colour colour) const;
		void DrawWindowEdge(Canvas& canvas, const Box& area) const;

		std::map<std::string, std::unique_ptr<Picture>> m_pictures;
		std::unique_ptr<Picture> m_lowestMedal; // the game has none for that level
	};
} // namespace menu
