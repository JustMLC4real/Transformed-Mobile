// The player's own choice of a file or a folder, and of where to put one: iOS shows a screen for it.
#pragma once
#include "apple.h"
#include <functional>

// chosen: on the main thread, not when the player goes back. What was chosen can only be read within it, and in what it starts
// between startAccessingSecurityScopedResource and the end of that.
void PickFile(UIViewController* over, std::function<void(NSURL*)> chosen);
void PickFolder(UIViewController* over, std::function<void(NSURL*)> chosen);
void PickPlaceFor(UIViewController* over, NSURL* file, std::function<void(NSURL*)> done); // puts a copy there
