// What the rest of the host has to do with playing together.
#pragma once
#include <string>

// The app goes to the background, or is back.
void SetOnlineAway(bool isAway);

// The code of the lobby that the player is in, once after each time that the player wants to send it to a friend; else "".
std::string CodeToSend();
