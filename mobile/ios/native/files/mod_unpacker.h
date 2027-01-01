// Takes a mod's files out of what its maker packed them in.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace files
{
	// What of a mod the player wants: of one with several versions only this one, and only the characters that are called so. Nothing:
	// all there is.
	struct ModPart
	{
		std::string version, character;
	};

	// Unpacks what the game can use of a mod (mod_places.h) to a folder. Throws std::runtime_error, in words for the player.
	void UnpackMod(const std::string& packed, const ModPart& wanted, const std::string& folder,
		const std::function<void(int64_t bytes, int64_t of)>& progress);

	// The one that has no files: how many racers there are in a race (guest/src/Mods.cpp).
	void WriteRacers(const std::string& folder, int racers);
} // namespace files
