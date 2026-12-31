// What GameBanana has for this game. Everything comes from there itself. All of this waits for the site, so it is for a thread of its
// own, and what goes wrong comes as a std::runtime_error. The Android app has the same in ModShop.java.
#pragma once
#include "menu/canvas.h"
#include "mods/mod.h"
#include <functional>

namespace mods
{
	std::vector<ModPointer> ListOfShop();
	Details DetailsInShop(const Mod& mod);
	std::shared_ptr<const menu::Picture> PictureInShop(const std::string& address);

	// Fetches a mod's file; false when it was stopped. goOn: as FetchFile's (site.h). Fails, in words for the player, when it is not what
	// its page says.
	bool FetchFromShop(const Choice& mod, const std::string& to, const std::function<bool(int64_t bytes)>& goOn);
} // namespace mods
