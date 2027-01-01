// What the rest of the host has to do with playing together.
#pragma once
#include <string>

// The app goes to the background, or is back.
void SetOnlineAway(bool isAway);

// The code with which a friend finds the lobby that the player is in; "" when there is none.
std::string OnlineCode();

// How often the player asked to see it: the app shows it when this has changed.
int OnlineCodeWasAsked();
