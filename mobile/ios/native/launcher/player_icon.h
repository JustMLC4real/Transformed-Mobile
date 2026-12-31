// The game's own icon, out of the player's copies of it: that of the iOS version, or without one, of the PC version's program. The
// app brings none of it.
#pragma once
#include "apple.h"
#include <string>

struct PlayerIcon
{
	UIImage* image; // nil: there is none
	bool isOfIos;
};

// appFolder: the app's own folder; game: the PC version's, or nothing.
PlayerIcon FindPlayerIcon(const std::string& appFolder, const std::string& game);
