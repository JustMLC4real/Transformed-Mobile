// A mod as GameBanana's list has it. The Android app has the same in Mod.java.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mods
{
	struct Mod
	{
		int id = 0;
		std::string name, maker;
		int likes = 0, views = 0;
		std::vector<std::string> smallPictures, pictures; // where they are: a small one of each, and the whole ones
		std::string inShort; // what it does, in a sentence; nothing as long as that is not known
		std::string record;  // all that the list has of it, as JSON: that is how the app remembers it (mod_library.h)

		std::string Page() const { return "https://gamebanana.com/mods/" + std::to_string(id); } // for in a browser
	};

	using ModPointer = std::shared_ptr<const Mod>;

	// A file of it, or one of the versions in a file.
	struct Choice
	{
		std::string name;
		int64_t size = 0;
		std::string url, md5, version;
		std::string character; // only those that are called so; nothing: all of them
		int racers = 0;        // in a race; then there is nothing to download
	};

	// What only its own page has.
	struct Details
	{
		std::string about;
		std::vector<Choice> choices; // more than one: the player has to choose; none: nothing that the game can use
		bool isPartlyForWindows = false; // and that part does nothing here
	};
} // namespace mods
