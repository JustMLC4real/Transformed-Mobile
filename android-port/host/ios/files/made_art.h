// What is made on the device out of the player's own copies of the game (host/art): the start screen's pictures, out of the PC
// version, and the touch buttons, the race screen and the pause menu, out of what is kept of the iOS version (ios_version.h). The
// app brings nothing of either. The Android app has the same in Art.java.
//
// files is everywhere the app's own folder, in which all of it is kept; data the Data folder of the PC version. An empty file marks
// what has been made, such as menu_made.7, with the version of the way it was made.
#pragma once
#include <string>

std::string MenuPictures(const std::string& files); // the folder that they are in
bool HasMenuPictures(const std::string& files);
void MakeMenuPictures(const std::string& data, const std::string& files);

// The folder with pictures of the touch buttons of one of the versions, for the page on which the player moves them; or nothing.
// Takes a moment the first time.
std::string ButtonPictures(const std::string& data, const std::string& files, bool isWindows);

// The same for the round buttons over the device's test; nothing without an iOS version.
std::string TestButtonPictures(const std::string& files);

bool HasTouchScreens(const std::string& files);
// They can't be made of the player's iOS version: it is an older one, and the game is as on Windows.
bool LacksTouchScreens(const std::string& files);
void MakeTouchScreens(const std::string& data, const std::string& files);
void ForgetTouchScreens(const std::string& files);
