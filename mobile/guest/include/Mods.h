// Not in the original: files of the player's mods go before the game's own (guest/src/Mods.cpp).
#pragma once

#include <string>

class SlFileSystem;
class SlFileSystemDefault;
class EventInfo;

// Makes the mods that the start screen chose (SASRT_MODS) known to the game's file library. Called by SeApp.cpp once the
// files that lie loose in the game's folder are known.
void AddMods(SlFileSystemDefault* loose);

// Gives a race as many racers as a mod wants. Called by GameDatabase.cpp for each event of the game.
void SetRacerCountOfMods(EventInfo& event);

// Lets the player choose a racer that only the consoles had, when a mod brings the models: the PC version has everything
// else. Called once the player's progress is known, and when it starts anew.
void OpenRacerOfMods();

// Where the last mod that is on has this file, seen from the game's Data folder and in lower case; "" when none has it.
std::string PathOfModFile(const char* name);

// The library asks its newest file system first. The packs come after the mods, so it has to know which one stays on top.
bool IsMods(const SlFileSystem* files);
