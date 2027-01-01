// The app on iOS: a window that the game draws on, the player's fingers, and the app going away and coming back.
//
// It opens with the start screen (launcher/launcher.h), where the player chooses the two versions of the game (files/game_files.h) the
// first time. In the documents, which the player sees with Finder and the Files app, are the game and the app's logs. For testing it
// starts the game at once when there are words in options.txt there, or it was given settings as dev/ios/race_ios.py does.
#include "apple.h"
#include "files/game_files.h"
#include "files/made_art.h"
#include "game_screen.h"
#include "invitation.h"
#include "launcher/launcher.h"
#include "launcher/run_logs.h"
#include "launcher/trouble.h"
#include "online/calls.h"
#include "pads.h"
#include "readout.h"
#include "run.h"
#include "test_overlay.h"
#include "tilt.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	// Without the start screen: its Low level (menu/options.cpp), so that tests are alike.
	NSString* const kUsualOptions = @"SASRT_SCENE=60 SART_FRAMECAP=60 SART_SHADOWLEVEL=2 SART_SHADOWQUALITY=1 "
									 "SART_LIGHTLEVEL=1 SART_AMBIENTOCCLUSION=0 SART_ANTIALIAS=1 SART_TEXTUREFILTER=2 "
									 "SART_TEXTURELEVEL=2 SART_MODELLEVEL=0 SART_WATERLEVEL=2 SART_REFLECTIONS=0 "
									 "SART_MOTIONBLUR=0 SART_LANGUAGE=en";

	NSString* FolderOf(NSSearchPathDirectory kind)
	{
		return NSSearchPathForDirectoriesInDomains(kind, NSUserDomainMask, YES).firstObject;
	}

	// The game looks for its ready-made shaders beside the saved game.
	void PutShaders(NSString* files)
	{
		NSFileManager* const manager = NSFileManager.defaultManager;
		NSString* const to = [files stringByAppendingPathComponent:@"shaders"];
		[manager removeItemAtPath:to error:nil];
		NSError* error = nil;
		if (![manager copyItemAtPath:[NSBundle.mainBundle pathForResource:@"shaders" ofType:nil] toPath:to error:&error])
		{
			Log("no shaders: %s", error.localizedDescription.UTF8String);
		}
	}

	std::string Files()
	{
		return FolderOf(NSApplicationSupportDirectory).fileSystemRepresentation;
	}

	std::string Documents()
	{
		return FolderOf(NSDocumentDirectory).fileSystemRepresentation;
	}

	TroubleWatch Watch()
	{
		return TroubleWatch(Files(), Documents() + "/run.log");
	}

	// What a test wants the game to have, or nil.
	NSString* TestOptions()
	{
		NSString* const file = [FolderOf(NSDocumentDirectory) stringByAppendingPathComponent:@"options.txt"];
		NSString* const words =
			[[NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding
										  error:nil] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
		if (getenv("SASRT_MENUTAPS")) // (menu_view.mm: the test goes through the start screen)
		{
			return nil;
		}
		const bool isGiven = getenv("SART_AUTORACE") || getenv("SART_AUTOMENU") || getenv("SART_AUTOEVENT");
		return words.length || isGiven ? words ?: @"" : nil;
	}

	NSString* UsualOptions()
	{
		const bool isMobile = HasTouchScreens(Files());
		return [kUsualOptions stringByAppendingString:isMobile ? @" SART_TOUCHMODE=mobile" : @" SART_TOUCHMODE=windows"];
	}

	void Start(const std::string& game, NSString* options, std::function<void()> ended)
	{
		NSString* const documents = FolderOf(NSDocumentDirectory);
		NSString* const files = FolderOf(NSApplicationSupportDirectory);
		PutShaders(files);
		StartGameScreen({game, files.fileSystemRepresentation,
							NSBundle.mainBundle.privateFrameworksPath.fileSystemRepresentation,
							documents.fileSystemRepresentation},
			options.UTF8String, std::move(ended));
	}
} // namespace

// ---- the view that the game draws on

@interface GameView : UIView
@end

@implementation GameView
{
	std::array<UITouch*, 10> _fingers; // each keeps its place as long as it is down
}

+ (Class)layerClass
{
	return CAMetalLayer.class;
}

// HostTouch's flags for a finger.
- (int)flagsOf:(UITouch*)touch
{
	constexpr int kMoves = 1, kGoesDown = 2, kGoesUp = 4, kTouches = 8;
	switch (touch.phase)
	{
	case UITouchPhaseBegan:
		return kGoesDown | kTouches;
	case UITouchPhaseEnded:
	case UITouchPhaseCancelled:
		return kGoesUp;
	default:
		return kMoves | kTouches;
	}
}

// All fingers on the screen, each time: one that isn't told of has gone up for the game, and iOS itself only tells which changed.
- (void)tellFingersOf:(UIEvent*)event
{
	const double scale = self.contentScaleFactor;
	int values[10 * 4];
	int count = 0;
	for (UITouch* const touch in [event touchesForView:self])
	{
		const int flags = [self flagsOf:touch];
		const bool isUp = touch.phase == UITouchPhaseEnded || touch.phase == UITouchPhaseCancelled;
		auto place = std::find(_fingers.begin(), _fingers.end(), touch);
		if (place == _fingers.end() && !isUp)
		{
			place = std::find(_fingers.begin(), _fingers.end(), nil);
		}
		if (place == _fingers.end())
		{
			continue;
		}
		if (!isUp)
		{
			*place = touch;
		}
		const CGPoint at = [touch locationInView:self];
		int* const finger = values + 4 * count++;
		finger[0] = int(place - _fingers.begin()) + 1;
		finger[1] = int(std::lround(at.x * scale));
		finger[2] = int(std::lround(at.y * scale));
		finger[3] = flags;
	}
	for (auto& touch : _fingers) // (now, as a finger that came down meanwhile may not take the place of one that went up)
	{
		if (touch && (touch.phase == UITouchPhaseEnded || touch.phase == UITouchPhaseCancelled))
		{
			touch = nil;
		}
	}
	if (count)
	{
		HostTouch(values, count);
	}
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tellFingersOf:event];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tellFingersOf:event];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tellFingersOf:event];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tellFingersOf:event];
}

@end

// ---- the screen

@interface GameController : UIViewController
@end

@implementation GameController
{
	bool _isStarted;
	Launcher* _launcher; // until the game starts
	TestOverlay* _test;
	UIView* _readout;
	Invitation* _invitation; // while the player can race with others
	UIBackgroundTaskIdentifier _stay; // UIBackgroundTaskInvalid, which is 0, when there is none
	bool _isPlaying, _hasPlayed, _wasTestStopped;
}

- (void)loadView
{
	self.view = [GameView new];
	self.view.multipleTouchEnabled = YES;
	self.view.backgroundColor = UIColor.blackColor;
}

- (BOOL)prefersStatusBarHidden
{
	return YES;
}

- (BOOL)prefersHomeIndicatorAutoHidden
{
	return YES;
}

- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures
{
	return UIRectEdgeAll;
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations
{
	return UIInterfaceOrientationMaskLandscape;
}

- (void)viewDidLayoutSubviews
{
	[super viewDidLayoutSubviews];
	const CGSize size = self.view.bounds.size;
	const bool isLying = size.width > size.height; // (at first it may still stand upright)
	if (isLying && !_isStarted)
	{
		[self open];
	}
	SetPictureTurned(self.view.window.windowScene.interfaceOrientation == UIInterfaceOrientationLandscapeLeft);
}

// The start screen, or the game when a test wants that.
- (void)open
{
	_isStarted = true;
	NSString* const words = files::GameFiles(Documents(), Files()).IsReady() ? TestOptions() : nil;
	if (words || ![self openMenu])
	{
		[self start:[NSString stringWithFormat:@"%@ %@", UsualOptions(), words ?: @""] isTest:false];
	}
}

- (Launcher*)openMenu
{
	__weak GameController* const weakSelf = self;
	_launcher = [[Launcher alloc] initOver:self
									 setup:{Files(), Documents(), [weakSelf](const std::string& options, bool isTest)
											   { [weakSelf leaveMenuFor:@(options.c_str()) isTest:isTest]; },
											   !_hasPlayed || HasRoomForGame()}];
	return _launcher;
}

- (void)leaveMenuFor:(NSString*)options isTest:(bool)isTest
{
	[_launcher close];
	_launcher = nil;
	[self start:options isTest:isTest];
}

- (void)start:(NSString*)options isTest:(bool)isTest
{
	RunLogs(Documents()).BeginGame();
	UIApplication.sharedApplication.idleTimerDisabled = YES;
	UIScreen* const screen = self.view.window.screen ?: UIScreen.mainScreen;
	self.view.contentScaleFactor = screen.nativeScale;
	const CGSize size = self.view.bounds.size;
	const int width = int(std::lround(size.width * screen.nativeScale));
	const int height = int(std::lround(size.height * screen.nativeScale));
	CAMetalLayer* const layer = static_cast<CAMetalLayer*>(self.view.layer);
	layer.drawableSize = CGSizeMake(width, height);
	SetGameWindow((__bridge void*)layer, width, height);
	unsetenv("SASRT_WATCH");
	if (!isTest) // (the test tells itself what went wrong in it)
	{
		_isPlaying = true;
		setenv("SASRT_WATCH", Watch().Noticed().c_str(), 1);
		Watch().SetPlaying(true);
	}
	if (!isTest)
	{
		GivePadsToGame(Files());
	}
	_hasPlayed = true;
	__weak GameController* const weakSelf = self;
	Start(files::GameFiles(Documents(), Files()).Folder(), options, [weakSelf] { dispatch_async(dispatch_get_main_queue(), ^{ [weakSelf endGame]; }); });
	const char* const numbers = getenv("SASRT_SHOWFPS");
	if (isTest)
	{
		_wasTestStopped = false;
		_test = [[TestOverlay alloc] initOver:self.view
									 pictures:MenuPictures(Files())
									  buttons:TestButtonPictures(Files())
										 quit:[weakSelf] { [weakSelf stopTest]; }];
		[self.view addSubview:_test];
	}
	if (!isTest && getenv("SASRT_ONLINE"))
	{
		_invitation = [[Invitation alloc] initOver:self];
	}
	if (!isTest && numbers && HasMenuPictures(Files()))
	{
		_readout = ShowReadout(self.view, atoi(numbers), MenuPictures(Files()));
	}
}

- (void)stopTest
{
	_wasTestStopped = true;
	StopDeviceTest();
}

// It has ended, by the player or after a test: the start screen is there again.
- (void)endGame
{
	const bool wasTest = _test != nil;
	TakePadsFromGame();
	[_readout removeFromSuperview];
	_readout = nil;
	[_invitation stop];
	_invitation = nil;
	[_test takeAway];
	_test = nil;
	if (_isPlaying)
	{
		_isPlaying = false;
		Watch().SetPlaying(false);
	}
	RunLogs(Documents()).BeginMenu();
	UIApplication.sharedApplication.idleTimerDisabled = getenv("SASRT_MENUTAPS") != nullptr;
	Launcher* const launcher = [self openMenu];
	if (!launcher)
	{
		_exit(0);
	}
	if (wasTest)
	{
		[launcher showResult:_wasTestStopped];
	}
}

// iOS has an app sleep a few seconds after it went away, and the lobby would be gone for the others, and for a friend that the
// player just sends the code. This asks for as long as iOS gives, which is about half a minute.
- (void)stayInLobby
{
	if (!IsInLobby())
	{
		return;
	}
	__weak GameController* const weakSelf = self;
	_stay = [UIApplication.sharedApplication beginBackgroundTaskWithExpirationHandler:^{ [weakSelf letSleep]; }];
}

- (void)letSleep
{
	if (_stay == UIBackgroundTaskInvalid)
	{
		return;
	}
	[UIApplication.sharedApplication endBackgroundTask:_stay];
	_stay = UIBackgroundTaskInvalid;
}

// The app comes to the front or goes away.
- (void)setInFront:(bool)isInFront
{
	SetGameInFront(isInFront);
	[_launcher setInFront:isInFront];
	if (_isPlaying)
	{
		Watch().SetPlaying(isInFront);
	}
	[self.view setNeedsLayout]; // (the game may have been put there meanwhile)
}

@end

// ---- the app

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@property(strong, nonatomic) UIWindow* window;
@end

@implementation AppDelegate

- (BOOL)application:(UIApplication*)application didFinishLaunchingWithOptions:(NSDictionary*)options
{
	[NSFileManager.defaultManager createDirectoryAtPath:FolderOf(NSApplicationSupportDirectory)
							withIntermediateDirectories:YES
											 attributes:nil
												  error:nil];
	RunLogs(Documents()).BeginMenu();
	application.idleTimerDisabled = getenv("SASRT_MENUTAPS") != nullptr; // (a test would find a black screen)
	[AVAudioSession.sharedInstance setCategory:AVAudioSessionCategorySoloAmbient error:nil];
	[AVAudioSession.sharedInstance setPreferredSampleRate:48000 error:nil];
	[AVAudioSession.sharedInstance setActive:YES error:nil];
	self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
	self.window.rootViewController = [GameController new];
	[self.window makeKeyAndVisible];
	return YES;
}

// By the shortcut on the home screen (launcher/home_shortcut.h): to be opened is all that it asks. (iOS ends an app that has no
// answer to this.)
- (BOOL)application:(UIApplication*)application openURL:(NSURL*)url options:(NSDictionary*)options
{
	return YES;
}

- (void)applicationWillResignActive:(UIApplication*)application
{
	[static_cast<GameController*>(self.window.rootViewController) setInFront:false];
}

- (void)applicationDidEnterBackground:(UIApplication*)application
{
	[static_cast<GameController*>(self.window.rootViewController) stayInLobby];
}

- (void)applicationWillEnterForeground:(UIApplication*)application
{
	[static_cast<GameController*>(self.window.rootViewController) letSleep];
}

- (void)applicationDidBecomeActive:(UIApplication*)application
{
	[AVAudioSession.sharedInstance setActive:YES error:nil];
	[static_cast<GameController*>(self.window.rootViewController) setInFront:true];
}

@end

int main(int argc, char* argv[])
{
	@autoreleasepool
	{
		return UIApplicationMain(argc, argv, nil, NSStringFromClass(AppDelegate.class));
	}
}
