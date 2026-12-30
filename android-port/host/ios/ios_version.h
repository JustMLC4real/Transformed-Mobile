// The touch buttons, the race screen and the pause menu of the iOS version, made on the device out of the player's own copy of it
// (an .ipa) and of the PC version (host/art). The app brings nothing of either. Without an .ipa the game has those of the PC
// version.
#pragma once
#include <string>

// files: the app's own folder, in which they are kept.
bool HasTouchScreens(const std::string& files);

// The .ipa that they can still be made of, or nothing: there is none, or it didn't work with that one.
std::string FindIosVersion(const std::string& documents, const std::string& files);

// Takes several seconds. data: the Data folder of the PC version. False: this .ipa can't be used, which the log tells why.
bool MakeTouchScreens(const std::string& ipa, const std::string& data, const std::string& files);
