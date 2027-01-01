// Lets the player send a friend the lobby's code with any app of the device, after choosing Invite in the lobby. The PC version
// opens Steam's page for it there.
#pragma once
#include "apple.h"

@interface Invitation : NSObject

- (instancetype)initOver:(UIViewController*)controller;
- (void)stop; // the game has ended

@end
