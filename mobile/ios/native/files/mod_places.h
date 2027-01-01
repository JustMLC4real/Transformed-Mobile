// What of a mod the game can use: files with the names of those in the game's packs, movies and sound (host/windows/mods.cpp), a saved
// game, and ReShade's presets. Makers of mods pack them each in their own way, in a folder more or less, so their places are found by
// the folders that the packs have. The Android app has the same in ModFiles.java, which also unpacks them (mod_unpacker.h).
#pragma once
#include <string>
#include <vector>

namespace files
{
	extern const std::string kSaveOfMod, kPresetsOfMod; // where its saved game goes, and the folder for presets

	// Whether a mod with these files does something here.
	bool CanUseMod(const std::vector<std::string>& paths);

	// Whether there is a program for Windows in it, or a part of one: that does nothing here.
	bool HasWindowsPart(const std::vector<std::string>& paths);

	// Where a file of a mod goes, seen from the game's Data folder; nowhere when it is nothing for the game.
	std::vector<std::string> PlacesOfModFile(const std::string& path);

	// The folder that such a place is seen from: a mod can have one for each of its versions.
	std::string VersionOfModFile(const std::string& path);

	// Its folders, when some have other versions of the same files, of which the game can have only one; else nothing.
	std::vector<std::string> VersionsOfMod(const std::vector<std::string>& paths);
} // namespace files
