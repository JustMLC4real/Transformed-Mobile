// How far the device test is, for the bar that the app shows over it (device_test.cpp).
#pragma once
#include "picture_check.h"

int TestLevel();       // which of the levels is drawn now; -1: the race has not begun
double TestProgress(); // from 0 to 1
void PauseTest(bool isPaused);
void AbandonTest(); // by the player: nothing more is measured or written, and the race just goes on
void ForgetTest();  // while there is no game: the next one can have another test, or none
void TestEnds(); // the app's own (game_screen.cpp): it ends the game. Once, on the drawing thread

bool IsDeviceTest();
bool TestWantsPicture(); // of the frame that comes now
void TestPicture(const SmallPicture& picture, float shape);
