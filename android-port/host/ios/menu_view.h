// The start screen on the device's screen: its pages (menu/pages.h), fingers, scrolling, and going through it with a controller.
#pragma once
#include "apple.h"
#include "menu/pages.h"

@interface MenuView : UIView

// pictures: the folder with what MakeStartScreen (host/art) made. Throws std::runtime_error when those can't be read.
- (instancetype)initOver:(UIView*)view
				pictures:(const std::string&)pictures
				 options:(menu::Options&)options
					host:(menu::Host)host;

@property(readonly) menu::Pages& pages;

- (void)renew; // draws it all anew, as something changed

// For what the app asks by itself or tells later. ask gives the question's number; close tells whether that one was still there.
- (int)ask:(const menu::Question&)question;
- (bool)close:(int)question;

- (void)padChanged; // the controller does something else now

@end
