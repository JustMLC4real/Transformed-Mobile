// Over the race of the device's test: that it is a test, which level is drawn, and how far it is; the way out, where the race has
// its pause button; and while it is paused what the game's own pause menu has: go on, or quit. It is paused when the app goes
// away, too. The Android app has the same in TestBar.java, ExitButton.java and TestPause.java.
#pragma once
#include "apple.h"
#include <functional>
#include <string>

@interface TestOverlay : UIView

// pictures: the folder with those of the start screen; buttons: with the round ones, or nothing. quit: the player ends the test.
// (When it is over by itself the game ends, and this has to be taken away.)
- (instancetype)initOver:(UIView*)view
				pictures:(const std::string&)pictures
				 buttons:(const std::string&)buttons
					quit:(std::function<void()>)quit;

- (void)takeAway;

@end
