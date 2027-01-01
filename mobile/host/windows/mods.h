// The files of the player's mods that the host itself reads: movies and sound. Those that the game reads come from
// guest/src/Mods.cpp, where it says how a mod lies in its folder.
#pragma once
#include <string>
#include <vector>

// Where the last mod that is on has this file, seen from the game's Data folder and in lower case; "" when none has it.
std::string PathInMods(const std::string& name);

// The sound packages of mods with names that the game doesn't ask for by itself; the last mod's first.
std::vector<std::string> SoundPackagesOfMods();
