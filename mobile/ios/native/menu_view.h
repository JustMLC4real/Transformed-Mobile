// The start screen on the device's screen: its pages (menu/pages.h), fingers, scrolling, and going through it with a controller.
#pragma once
#include "apple.h"
#include "menu/pages.h"

@interface MenuView : UIView

// pictures: the folder with what MakeStartScreen (host/art) made; nothing: they aren't there yet, and it has the plain look and shows
// only the files. Throws std::runtime_error when they can't be read.
- (instancetype)initOver:(UIView*)view
				pictures:(const std::string&)pictures
				 options:(menu::Options&)options
					host:(menu::Host)host;

@property(readonly) menu::Pages& pages;

- (void)renew;           // draws it all anew, as something changed
- (void)renewProgress;   // only how far the copying is
- (void)rest;            // takes no presses for a moment: those were still for the slot machine

// For what the app asks by itself or tells later. ask gives the question's number; close tells whether that one was still there.
- (int)ask:(const menu::Question&)question;
- (bool)close:(int)question;
- (void)answer:(int)button; // as when the player presses that button of the question
- (void)renewTyped;			// the player typed something (menu::Question::typed)

- (void)padChanged; // the controller does something else now

@end
