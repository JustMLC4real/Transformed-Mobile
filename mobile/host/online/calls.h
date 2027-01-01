// What the rest of the host has to do with playing together.
#pragma once
#include <string>

// The app goes to the background, or is back.
void SetOnlineAway(bool isAway);

// Whether the player is in a lobby or a race with others.
bool IsInLobby();

// What a log may say of the options that the game gets: the server's name isn't for what players share.
std::string WithoutServer(const std::string& options);

// The code of the lobby that the player is in, once after each time that the player wants to send it to a friend; else "".
std::string CodeToSend();
