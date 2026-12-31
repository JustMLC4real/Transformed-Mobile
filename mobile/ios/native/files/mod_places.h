// What of a mod the game can use: files with the names of those in the game's packs. Makers of mods pack them each in their own way,
// in a folder more or less, so their places are found by the folders that the packs have. The Android app has the same in
// ModFiles.java, which also unpacks them (mod_unpacker.h).
#pragma once
#include <string>
#include <vector>

namespace files
{
	// Whether a mod with these files does something here: not one that changes Windows' program, or runs one itself.
	bool CanUseMod(const std::vector<std::string>& paths);

	// Where a file of a mod goes, seen from the game's Data folder; nowhere when it is not one of the game's.
	std::vector<std::string> PlacesOfModFile(const std::string& path);

	// The folder that such a place is seen from: a mod can have one for each of its versions.
	std::string VersionOfModFile(const std::string& path);

	// The folders with other versions of the same files, of which the game can have only one; empty when there are none.
	std::vector<std::string> VersionsOfMod(const std::vector<std::string>& paths);
} // namespace files
