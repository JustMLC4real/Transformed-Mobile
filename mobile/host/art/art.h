// Makes the app's look out of the player's own two copies of the game, on the device itself: the start screen's
// pictures and letters from the Windows version, and the touch buttons, the race screen and the pause menu from the iOS
// version. The app brings nothing of either, and what is made here stays on the device.
//
// How the files hang together, each building on those before it:
//   bytes          reading, checking and writing data
//   packs          finding a file in the game's packs
//   pictures       unpacking pictures
//   scene          a screen of the game: objects, movements, letters, texts; pc_scene and ios_scene unpack each version's
//   game_file      making files of the game's own kinds
//   letters        the Windows version's sharper letters at the iOS version's sizes
//   start_screen, touch_buttons (with badges), race_screen, pause_menu: what is made
//   deflate64      apart from the rest: unpacks a kind of .zip that Android can't
//   jni            what Art.java calls
// test/art_test.py checks all of it.
#pragma once
#include "bytes.h"
#include "game_file.h"
#include "letters.h"
#include "scene.h"

namespace art
{
	// What is wrong with the player's files comes out as a std::exception (Fail).

	// data: the PC version's Data folder; needs only its Frontend pack. Makes pictures (.png) and fonts (.png and .txt)
	// in out.
	void MakeStartScreen(const std::string& data, const std::string& out);

	// ios: the folder with what the app keeps of the iOS version (Art.java's IOS).
	// Makes touch_ios.tex (all pictures), hud_ios.bin, intro_ios.bin and pause_ios.bin in out.
	void MakeTouchScreens(const std::string& data, const std::string& ios, const std::string& out);

	// Makes the round buttons that the app shows over its device test (.png) in out, those of the pause menu: exit.png
	// (small, without room for a word), resume.png and quit.png, and a _red one of each for when it is pressed.
	void MakeTestButtons(const std::string& ios, const std::string& out);

	// Makes the touch buttons as pictures in out, for the page on which the player moves them: wheel.png, drift.png,
	// item.png and pause.png, and of the Windows version also stunt.png and lookback.png.
	void MakeIosButtonPictures(const std::string& ios, const std::string& out);
	void MakeWindowsButtonPictures(const std::string& data, const std::string& out);

	// Unpacks Deflate64, from one file to another. Whoever reads the outcome sees by its size and sum whether all of it
	// came.
	void UnpackDeflate64(int from, int64_t offset, int64_t size, int to);

	// ---- the parts of MakeTouchScreens

	struct OwnedPicture
	{
		Id name;
		Picture picture;
	};

	void AddBadges(PcScene& hudElements, std::vector<OwnedPicture>& pictures);
	std::vector<OwnedPicture> MakeButtons(IosScene& hudElements);

	// Makes hud_ios.bin; adds the pictures and pages of letters that it shows.
	void MakeRaceScreen(IosScene& ios, PcScene& pc, const Letters& letters, const std::string& out,
		std::vector<OwnedPicture>& pictures);

	// The same text in both versions.
	struct TextPair
	{
		std::string pc, ios;
	};

	// Makes intro_ios.bin, the introduction of a track; it uses the race screen's letters.
	void MakeIntroduction(IosScene& ios, PcScene& pc, IosScene& raceScreen, const Letters& letters,
		const std::vector<TextPair>& texts, const std::string& out);

	void MakePauseMenu(const std::string& ios, const Letters& letters, const std::string& out);
} // namespace art
