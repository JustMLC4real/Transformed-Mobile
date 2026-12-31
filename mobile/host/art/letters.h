// The letters of the race screen, its introduction and the pause menu. Both versions of the game use the same two
// typefaces, but the Windows version's letters are larger: those are used, at the size that the text has in the iOS
// version, and white as there.
#pragma once
#include "game_file.h"
#include "scene.h"
#include <map>

namespace art
{
	struct Typeface
	{
		struct Place
		{
			int x, y;
		};

		Typeface(PcScene& scene, Id name);

		Font font;
		Picture page;                // all its letters, in white
		std::map<int, Place> places; // of the letters on it, by their number in the font
	};

	struct Scale
	{
		double across, down; // in heights of the screen
	};

	struct Letters
	{
		explicit Letters(PcScene& hudElements); // the scene that has both typefaces

		Typeface bold, din;

		const Typeface& For(Id iosFont) const { return IsDin(iosFont) ? din : bold; }

		static bool IsDin(Id iosFont);
	};

	// How large the typeface has to be for its texts to be as large as those with the iOS version's own font.
	Scale ScaleLike(IosScene& scene, const Font& iosFont, const Typeface& typeface);

	// Adds a font to a file for the game; returns where. pageName: the picture with the letters.
	uint32_t AddFont(
		LinkedData& to, Id name, const Typeface& typeface, Id pageName, int lineHeight, double scaleX, double scaleY);
} // namespace art
