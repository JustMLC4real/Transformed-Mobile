// Lets the player type something. The start screen shows it, in the look of the game; what the keyboard types into is a field of
// iOS's own that is not seen.
#pragma once
#include "menu_view.h"

struct WantedText
{
	std::string title, now; // now: what was there
	UIReturnKeyType key;    // what the keyboard's own button says; it does what the first button does
	std::vector<std::string> buttons;
	std::vector<std::function<void(const std::string&)>> actions; // each gets what was typed; the last button only closes it
};

void AskToType(MenuView* menu, const WantedText& wanted);
