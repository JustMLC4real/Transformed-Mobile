// How far the device test is, for the bar that the app shows over it (device_test.cpp).
#pragma once
#include "picture_check.h"

int TestLevel();       // which of the levels is drawn now; -1: the race has not begun
double TestProgress(); // from 0 to 1
void PauseTest(bool isPaused);
void TestEnds(); // the app's own (game_screen.cpp): on the drawing thread, and it doesn't come back

bool IsDeviceTest();
bool TestWantsPicture(); // of the frame that comes now
void TestPicture(const SmallPicture& picture, float shape);
