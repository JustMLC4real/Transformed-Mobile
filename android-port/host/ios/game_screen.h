// The iOS app's game screen: what the app (app.mm) tells the game, and what the graphics and the sound ask
// (game_screen.mm). host/app/game_screen.cpp is the one of Android.
#pragma once
#include <string>

// game: the PC version's folder. files: where the app keeps the saved game and its own files. parts: the folder of the
// app with the game's library and the renderer. documents: what the player sees of the app in Finder.
struct GameFolders
{
	std::string game, files, parts, documents;
};

// options: words such as SART_LANGUAGE=en, as the Android app has them. With -chiptest the game doesn't start: the
// graphics chip is tested (chip/chip_test.h), and chip_test.txt in the documents tells how that went.

void StartGameScreen(const GameFolders& folders, const std::string& options);

void SetGameWindow(void* metalLayer, int width, int height); // in pixels, before the game starts
void SetGameInFront(bool isInFront);
int GameFrames(); // that were shown so far

// The device's test (app/device_test.h), which has the game's thread wait while it is paused.
void PauseDeviceTest(bool isPaused);
bool HasDeviceTestEnded(); // the game stands still from then on
