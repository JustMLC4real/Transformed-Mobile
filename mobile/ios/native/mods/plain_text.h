// What the maker of a mod wrote, without the signs of a page. The same comes of it as on Android (Html.fromHtml, in Mod.java).
#pragma once
#include <string>

namespace mods
{
	std::string PlainText(const std::string& page);
	// Its first sentence, which mostly says what the mod does.
	std::string FirstSentence(const std::string& page);
} // namespace mods
