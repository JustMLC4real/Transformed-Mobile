// What is made on the device out of the player's own copies of the game (host/art): the start screen's pictures, out of
// the PC version, and the touch buttons, the race screen and the pause menu of the iOS version, out of an .ipa. The app
// brings nothing of either. Without an .ipa the game has the buttons and screens of the PC version.
#pragma once
#include <string>

// data: the Data folder of the PC version; files: the app's own folder, in which all of it is kept.

std::string MenuPictures(const std::string& files); // the folder that they are in
bool HasMenuPictures(const std::string& files);
// Takes a few seconds. False: it didn't work, which the log tells why.
bool MakeMenuPictures(const std::string& data, const std::string& files);

// The folder with pictures of the touch buttons of one of the versions, for the page on which the player moves them; or
// nothing. Takes a moment the first time.
std::string ButtonPictures(const std::string& data, const std::string& files, bool isWindows);

// The same for the round buttons over the device's test; nothing without an iOS version.
std::string TestButtonPictures(const std::string& files);

bool HasTouchScreens(const std::string& files);

// The .ipa that they can still be made of, or nothing: there is none, or it didn't work with that one.
std::string FindIosVersion(const std::string& documents, const std::string& files);

std::string IosIcon(const std::string& files); // the file with the icon of the iOS version, when there is one
// For one that was taken before the app kept its icon: out of the .ipa, when that is still in the documents.
void KeepIosIcon(const std::string& documents, const std::string& files);

// What became of an .ipa.
enum class Taken
{
	kYes,
	kNoButtons, // it is another version of the game, without the buttons that the app knows
	kNotIt      // it isn't the game, or it is damaged
};

// Takes several seconds. When it isn't taken, what there was stays, and the log tells why.
Taken MakeTouchScreens(const std::string& ipa, const std::string& data, const std::string& files);
