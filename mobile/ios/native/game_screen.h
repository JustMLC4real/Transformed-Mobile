// The iOS app's game screen: what the app (app.mm) tells the game, and what the graphics and the sound ask
// (game_screen.mm). android/native/game_screen.cpp is the one of Android.
#pragma once
#include <functional>
#include <string>

// game: the PC version's folder. files: where the app keeps the saved game and its own files. parts: the folder of the
// app with the game's library and the renderer. documents: what the player sees of the app in Finder.
struct GameFolders
{
	std::string game, files, parts, documents;
};

// options: words such as SART_LANGUAGE=en, as the Android app has them. With -chiptest the game doesn't start: the
// graphics chip is tested (chip/chip_test.h), and chip_test.txt in the documents tells how that went.

// ended: on a thread of its own, when the game has ended; it can be started again then.
void StartGameScreen(const GameFolders& folders, const std::string& options, std::function<void()> ended);
void AskGameToEnd(); // as its window's button to close does on Windows

// Whether there is memory enough to start it again: a little of it stays taken each time.
bool HasRoomForGame();

void SetGameWindow(void* metalLayer, int width, int height); // in pixels, before the game starts
void SetGameInFront(bool isInFront);
int GameFrames(); // that were shown so far

// The device's test (app/device_test.h), which has the game's thread wait while it is paused. When it is over the game ends.
void PauseDeviceTest(bool isPaused);
void StopDeviceTest(); // by the player
