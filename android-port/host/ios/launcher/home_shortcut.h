// A shortcut on the home screen that opens the app, with a picture of its own: iOS lets an app have no icon that didn't come with
// it. It is a profile, which the player allows once in the device's settings. Another one takes the place of the one before.
#pragma once
#include "apple.h"
#include <string>

// Opens Safari, which gets the profile from the app itself: nothing goes over the internet. False: that isn't possible.
bool OfferShortcut(UIImage* icon, const std::string& about);
