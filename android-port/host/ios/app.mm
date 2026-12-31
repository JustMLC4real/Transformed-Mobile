// The app on iOS: a window that the game draws on, the player's fingers, and the app going away and coming back.
//
// The player puts the folder of the PC version in the app's documents, with Finder or the Files app, and the iOS version (an
// .ipa) as well for its touch buttons and race screen. The first time it makes what it needs out of those (ios_version.h), and
// from then on it opens with the start screen (launcher/launcher.h). Beside them it keeps its logs in the documents. For testing it starts
// the game at once when there are words in options.txt there, or it was given settings as dev/race_ios.py does.
#include "apple.h"
#include "game_screen.h"
#include "ios_version.h"
#include "launcher/file_picker.h"
#include "launcher/game_files.h"
#include "launcher/launcher.h"
#include "launcher/run_logs.h"
#include "launcher/trouble.h"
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

	void Start(NSString* game, NSString* options, std::function<void()> ended)
	{
		NSString* const documents = FolderOf(NSDocumentDirectory);
		NSString* const files = FolderOf(NSApplicationSupportDirectory);
		PutShaders(files);
		StartGameScreen({game.fileSystemRepresentation, files.fileSystemRepresentation,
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

- (void)tell:(NSSet<UITouch*>*)touches flags:(int)flags
{
	const double scale = self.contentScaleFactor;
	int values[10 * 4];
	int count = 0;
	for (UITouch* touch in touches)
	{
		auto place = std::find(_fingers.begin(), _fingers.end(), touch);
		if (place == _fingers.end())
		{
			place = std::find(_fingers.begin(), _fingers.end(), nil);
		}
		if (place == _fingers.end())
		{
			continue;
		}
		const bool isUp = flags & 4;
		*place = isUp ? nil : touch;
		const CGPoint at = [touch locationInView:self];
		int* const finger = values + 4 * count++;
		finger[0] = int(place - _fingers.begin()) + 1;
		finger[1] = int(std::lround(at.x * scale));
		finger[2] = int(std::lround(at.y * scale));
		finger[3] = flags;
	}
	if (count)
	{
		HostTouch(values, count);
	}
}

// (the flags are those of HostTouch)

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tell:touches flags:2 | 8];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tell:touches flags:1 | 8];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tell:touches flags:4];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self tell:touches flags:4];
}

@end

// ---- the screen

@interface GameController : UIViewController
@end

@implementation GameController
{
	bool _isStarted;
	UILabel* _message;
	UIButton* _choose;
	Launcher* _launcher; // until the game starts
	TestOverlay* _test;
	UIView* _readout;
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
		[self startIfThere];
	}
	SetPictureTurned(self.view.window.windowScene.interfaceOrientation == UIInterfaceOrientationLandscapeLeft);
}

- (void)startIfThere
{
	NSString* const game = FindGame();
	if (!game)
	{
		[self askForGame];
		return;
	}
	const std::string files = Files();
	const bool hasMenu = HasMenuPictures(files);
	const std::string problem = GameProblem(game);
	if (!problem.empty() && !hasMenu) // (the start screen tells it too)
	{
		[self askForGame];
		[self say:@(problem.c_str())];
		return;
	}
	_isStarted = true;
	[_choose removeFromSuperview];
	const std::string ipa = HasTouchScreens(files) || !problem.empty() ? "" : FindIosVersion(Documents(), files);
	if (ipa.empty() && hasMenu)
	{
		[self open];
		return;
	}
	[self say:@"Making the start screen and the touch buttons out of your copies of the game. This is only done once."];
	const std::string data = [game stringByAppendingPathComponent:@"Data"].fileSystemRepresentation;
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		if (!hasMenu)
		{
			MakeMenuPictures(data, files);
		}
		if (!ipa.empty())
		{
			MakeTouchScreens(ipa, data, files);
		}
		dispatch_async(dispatch_get_main_queue(), ^{ [self open]; });
	});
}

// The start screen, or the game when a test wants that, or when there is no start screen.
- (void)open
{
	[_message removeFromSuperview];
	if (NSString* const words = TestOptions())
	{
		[self start:[NSString stringWithFormat:@"%@ %@", UsualOptions(), words] isTest:false];
		return;
	}
	if (!HasMenuPictures(Files()) || ![self openMenu])
	{
		[self start:UsualOptions() isTest:false];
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
	Start(FindGame(), options, [weakSelf] { dispatch_async(dispatch_get_main_queue(), ^{ [weakSelf endGame]; }); });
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
	else if (numbers && HasMenuPictures(Files()))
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

- (void)askForGame
{
	[self say:@"Choose the folder of the PC version, if it is on this device. Or in Finder or iTunes on a computer: choose this "
			   "device, then Files, and drag the folder onto Sonic Transformed. The .ipa of the iOS version can go there too, for "
			   "its touch buttons."];
	if (_choose)
	{
		return;
	}
	_choose = [UIButton buttonWithType:UIButtonTypeSystem];
	[_choose setTitle:@"Choose folder" forState:UIControlStateNormal];
	_choose.titleLabel.font = [UIFont boldSystemFontOfSize:20];
	const CGSize size = self.view.bounds.size;
	_choose.frame = CGRectMake(size.width / 2 - 110, size.height - 90, 220, 50);
	[_choose addTarget:self action:@selector(chooseGame) forControlEvents:UIControlEventTouchUpInside];
	[self.view addSubview:_choose];
}

- (void)chooseGame
{
	__weak GameController* const weakSelf = self;
	PickFolder(self, [weakSelf](NSURL* chosen) { [weakSelf takeGame:chosen]; });
}

- (void)takeGame:(NSURL*)chosen
{
	_choose.enabled = NO;
	__weak GameController* const weakSelf = self;
	TakeGame(chosen,
		[weakSelf](int64_t done, int64_t of)
		{ [weakSelf say:[NSString stringWithFormat:@"Copying the game: %lld of %lld MB", done >> 20, of >> 20]]; },
		[weakSelf](const std::string& problem) { [weakSelf finishTaking:problem]; });
}

- (void)finishTaking:(const std::string&)problem
{
	_choose.enabled = YES;
	if (problem.empty())
	{
		[self startIfThere];
	}
	else
	{
		[self say:@(problem.c_str())];
	}
}

- (void)say:(NSString*)text
{
	if (!_message)
	{
		_message = [[UILabel alloc] initWithFrame:CGRectInset(self.view.bounds, 40, 20)];
		_message.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
		_message.numberOfLines = 0;
		_message.textAlignment = NSTextAlignmentCenter;
		_message.textColor = UIColor.whiteColor;
		[self.view addSubview:_message];
	}
	_message.text = text;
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
