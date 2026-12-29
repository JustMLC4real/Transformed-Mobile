// Watches over the game while it is played.
#pragma once
#include "picture_check.h"

void WatchRaceUpdate();   // after each update of a race, on the game's thread
void WatchFrame();        // after each frame, on the drawing thread
bool WatchWantsPicture(); // of the frame that comes now
void WatchPicture(const SmallPicture& picture);
