// The app on iOS: a window that the game draws on, the player's fingers, and the app going away and coming back.
//
// The player puts the folder of the PC version in the app's documents, with Finder or the Files app, and the iOS version (an
// .ipa) as well for its touch buttons and race screen. Beside them the app keeps run.log there, and reads options.txt when
// there is one.
#include "apple.h"
#include "game_screen.h"
#include "ios_version.h"
#include "run.h"
#include "tilt.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>

namespace
{
	// The Low level of the Android app (SettingList.java), until this app has settings of its own.
	NSString* const kUsualOptions = @"SASRT_SCENE=60 SART_FRAMECAP=60 SART_SHADOWLEVEL=2 SART_SHADOWQUALITY=1 "
									 "SART_LIGHTLEVEL=1 SART_AMBIENTOCCLUSION=0 SART_ANTIALIAS=1 SART_TEXTUREFILTER=2 "
									 "SART_TEXTURELEVEL=2 SART_MODELLEVEL=0 SART_WATERLEVEL=2 SART_REFLECTIONS=0 "
									 "SART_MOTIONBLUR=0 SART_LANGUAGE=en";

	NSString* FolderOf(NSSearchPathDirectory kind)
	{
		return NSSearchPathForDirectoriesInDomains(kind, NSUserDomainMask, YES).firstObject;
	}

	bool HasGame(NSString* folder)
	{
		NSString* const mark = [folder stringByAppendingPathComponent:@"Data/GameAssets.toc"];
		return [NSFileManager.defaultManager fileExistsAtPath:mark];
	}

	// The PC version's folder: the documents themselves, or a folder in them. nil: it isn't there.
	NSString* FindGame()
	{
		NSString* const documents = FolderOf(NSDocumentDirectory);
		if (HasGame(documents))
		{
			return documents;
		}
		for (NSString* name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:documents error:nil])
		{
			NSString* const folder = [documents stringByAppendingPathComponent:name];
			if (HasGame(folder))
			{
				return folder;
			}
		}
		return nil;
	}

	void LogToFile(NSString* path)
	{
		const int file = open(path.fileSystemRepresentation, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0660);
		if (file >= 0)
		{
			g_logFile = file;
			dup2(file, STDOUT_FILENO);
			dup2(file, STDERR_FILENO);
		}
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

	// Before anything else: the log, and the app's own folder.
	void Prepare()
	{
		[NSFileManager.defaultManager createDirectoryAtPath:FolderOf(NSApplicationSupportDirectory)
								withIntermediateDirectories:YES
												 attributes:nil
													  error:nil];
		LogToFile([FolderOf(NSDocumentDirectory) stringByAppendingPathComponent:@"run.log"]);
	}

	void Start(NSString* game)
	{
		NSString* const documents = FolderOf(NSDocumentDirectory);
		NSString* const files = FolderOf(NSApplicationSupportDirectory);
		PutShaders(files);
		const bool isMobile = HasTouchScreens(files.fileSystemRepresentation);
		NSString* const usual =
			[kUsualOptions stringByAppendingString:isMobile ? @" SART_TOUCHMODE=mobile" : @" SART_TOUCHMODE=windows"];
		NSString* const own = [NSString stringWithContentsOfFile:[documents stringByAppendingPathComponent:@"options.txt"]
														encoding:NSUTF8StringEncoding
														   error:nil];
		NSString* const options = own ? [NSString stringWithFormat:@"%@ %@", usual, own] : usual;
		StartGameScreen({game.fileSystemRepresentation, files.fileSystemRepresentation,
							NSBundle.mainBundle.privateFrameworksPath.fileSystemRepresentation,
							documents.fileSystemRepresentation},
			options.UTF8String);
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
	_isStarted = true;
	Prepare();
	const std::string files = FolderOf(NSApplicationSupportDirectory).fileSystemRepresentation;
	const std::string ipa = HasTouchScreens(files)
								? ""
								: FindIosVersion(FolderOf(NSDocumentDirectory).fileSystemRepresentation, files);
	if (ipa.empty())
	{
		[self start:game];
		return;
	}
	[self say:@"Making the touch buttons and the race screen out of your iOS version. This is only done once."];
	const std::string data = [game stringByAppendingPathComponent:@"Data"].fileSystemRepresentation;
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		MakeTouchScreens(ipa, data, files);
		dispatch_async(dispatch_get_main_queue(), ^{ [self start:game]; });
	});
}

- (void)start:(NSString*)game
{
	[_message removeFromSuperview];
	UIScreen* const screen = self.view.window.screen ?: UIScreen.mainScreen;
	self.view.contentScaleFactor = screen.nativeScale;
	const CGSize size = self.view.bounds.size;
	const int width = int(std::lround(size.width * screen.nativeScale));
	const int height = int(std::lround(size.height * screen.nativeScale));
	CAMetalLayer* const layer = static_cast<CAMetalLayer*>(self.view.layer);
	layer.drawableSize = CGSizeMake(width, height);
	SetGameWindow((__bridge void*)layer, width, height);
	Start(game);
}

- (void)askForGame
{
	[self say:@"Put the folder of the PC version in this app: in Finder, choose this device, then Files, and drag the folder "
			   "onto Sonic Transformed. For the touch buttons of the iOS version, drag its .ipa file there too. Then open the "
			   "app again."];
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
	application.idleTimerDisabled = YES;
	[AVAudioSession.sharedInstance setCategory:AVAudioSessionCategorySoloAmbient error:nil];
	[AVAudioSession.sharedInstance setPreferredSampleRate:48000 error:nil];
	[AVAudioSession.sharedInstance setActive:YES error:nil];
	self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
	self.window.rootViewController = [GameController new];
	[self.window makeKeyAndVisible];
	return YES;
}

- (void)applicationWillResignActive:(UIApplication*)application
{
	SetGameInFront(false);
}

- (void)applicationDidBecomeActive:(UIApplication*)application
{
	[AVAudioSession.sharedInstance setActive:YES error:nil];
	SetGameInFront(true);
	[self.window.rootViewController.view setNeedsLayout]; // (the game may have been put there meanwhile)
}

@end

int main(int argc, char* argv[])
{
	@autoreleasepool
	{
		return UIApplicationMain(argc, argv, nil, NSStringFromClass(AppDelegate.class));
	}
}
