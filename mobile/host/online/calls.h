// What the rest of the host has to do with playing together.
#pragma once
#include <string>

// The app goes to the background, or is back.
void SetOnlineAway(bool isAway);

// What the app tells the player now: the code with which a friend finds the lobby that the player is in, for a while after
// the player asked for it; "?" when no lobby has the code that the player gave; else "".
std::string OnlineNote();
