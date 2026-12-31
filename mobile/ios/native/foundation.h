// Apple's Foundation, for the files of the app that need no screen; those also run on a Mac (dev/ios, test/ios). apple.h has the
// rest.
#pragma once
#import <Foundation/Foundation.h>

// The host's own. (guest.h, which has it, uses a name that Apple's headers have too.)
void Log(const char* format, ...) __attribute__((format(printf, 1, 2)));
