// Numbers in the game's own letters at the top of the picture: how many frames a second the game draws, how much memory it takes,
// and how warm the battery is; where that can't be read, how hot iOS says the device is, of 4.
#pragma once
#include "apple.h"
#include <string>

// numbers: how many to show. pictures: the folder with the start screen's, for the letters.
// Gives it, to be taken away; nil when that doesn't work.
UIView* ShowReadout(UIView* over, int numbers, const std::string& pictures);
