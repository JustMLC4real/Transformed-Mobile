// The start screen with all that it can do (menu_view.h draws it): starting the game and the device's test, the player's files and
// progress, the log and a report with it, and new versions. The Android app has the same in LauncherActivity.java and the classes
// beside it.
#pragma once
#include "apple.h"
#include <functional>
#include <string>

struct LauncherSetup
{
	std::string files, documents; // the app's own folder, and what the player sees of it in Finder
	std::function<void(const std::string&, bool isTest)> begin; // gets the settings as the game takes them
};

@interface Launcher : NSObject

// nil: its pictures can't be read, which the log tells.
- (instancetype)initOver:(UIViewController*)controller setup:(const LauncherSetup&)setup;

// After the device's test: its result. The game can't begin once more then, as that needs a fresh start of the app.
- (void)showResult:(bool)wasStopped;

// Whether the app is in front: only then it is to be heard.
- (void)setInFront:(bool)isInFront;

- (void)close;

@end
