// Takes a mod's files out of what its maker packed them in.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace files
{
	// Unpacks what the game can use of a mod (mod_places.h) to a folder; of one with several versions only this one. Throws
	// std::runtime_error, in words for the player.
	void UnpackMod(const std::string& packed, const std::string& version, const std::string& folder,
		const std::function<void(int64_t bytes, int64_t of)>& progress);
} // namespace files
