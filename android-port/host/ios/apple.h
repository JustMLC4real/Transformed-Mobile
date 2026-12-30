// Apple's own headers, for the files of the app. One of their types has a name that the host uses too (guest.h).
#pragma once
#define Handle AppleHandle
#import <AVFoundation/AVFoundation.h>
#import <CoreMotion/CoreMotion.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UIKit/UIKit.h>
#undef Handle
