#include "launcher/launcher.h"
#include "guest.h"
#include "ios_version.h"
#include "launcher/file_picker.h"
#include "launcher/game_files.h"
#include "launcher/home_shortcut.h"
#include "launcher/player_icon.h"
#include "launcher/run_logs.h"
#include "launcher/save_file.h"
#include "launcher/trouble.h"
#include "launcher/web.h"
#include "menu/device_test.h"
#include "menu/words.h"
#include "menu_view.h"
#include "pads.h"
#include "sound/menu_sound.h"
#include <cmath>
#include <optional>
#include <unistd.h>

using menu::Say;

namespace
{
#include "github.inl"

	const std::string kReports = std::string("https://github.com/") + kGitHub + "/issues";
	const std::string kUpdates = std::string("https://api.github.com/repos/") + kGitHub + "/releases/latest";
	const std::string kKnown =
		std::string("https://raw.githubusercontent.com/") + kGitHub + "/main/android-port/known_problems.json";

	// The test's race: one of the heaviest tracks, always the same, and nothing that lets the chips slow down.
	const std::string kTestRace = " SART_AUTORACE=2,1 SART_AUTOHUD=1 SART_SEED=5 SART_SKIPINTRO=1 SART_FRAMECAP=0 "
								  "SASRT_SOUND=mute";
	constexpr int kSmooth = 30; // frames a second: with fewer the player is told so

	std::string TextOf(NSString* text)
	{
		return text.UTF8String ?: "";
	}

	std::string Version()
	{
		return TextOf([NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"]);
	}

	std::string Credits()
	{
		NSString* const file = [NSBundle.mainBundle pathForResource:@"credits" ofType:@"txt"];
		return ReadFile(TextOf(file));
	}

	std::string LanguageOfDevice()
	{
		NSDictionary* const parts = [NSLocale componentsFromLocaleIdentifier:NSLocale.preferredLanguages.firstObject];
		return TextOf(parts[NSLocaleLanguageCode]);
	}

	menu::Device DeviceOf(UIView* view, const std::string& files)
	{
		const CGSize size = view.bounds.size;
		const double scale = (view.window.screen ?: UIScreen.mainScreen).nativeScale;
		return {int(std::lround(size.width * scale)), int(std::lround(size.height * scale)), LanguageOfDevice(),
			HasTouchScreens(files), CanDeviceShake()};
	}

	void After(double seconds, dispatch_block_t then)
	{
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(seconds * NSEC_PER_SEC)), dispatch_get_main_queue(), then);
	}
} // namespace

@implementation Launcher
{
	__weak UIViewController* _controller;
	LauncherSetup _setup;
	std::unique_ptr<menu::Options> _options;
	MenuView* _menu;
	bool _isAfterTest;
}

- (instancetype)initOver:(UIViewController*)controller setup:(const LauncherSetup&)setup
{
	if (!(self = [super init]))
	{
		return nil;
	}
	_controller = controller;
	_setup = setup;
	_options = std::make_unique<menu::Options>(setup.files, DeviceOf(controller.view, setup.files));
	try
	{
		_menu = [[MenuView alloc] initOver:controller.view
								  pictures:MenuPictures(setup.files)
								   options:*_options
									  host:[self host]];
	}
	catch (const std::exception& error)
	{
		Log("no start screen: %s", error.what());
		return nil;
	}
	[controller.view addSubview:_menu];
	[self lookAtFiles];
	__weak MenuView* const menu = _menu;
	WatchPads([menu] { [menu padChanged]; });
	__weak Launcher* const weakSelf = self;
	After(1.5, ^{ [weakSelf offerAtStart]; }); // (when the logo has come in)
	[self setInFront:true];
	return self;
}

- (void)setInFront:(bool)isInFront
{
	NSString* const game = FindGame();
	if (isInFront && game)
	{
		StartMenuSound(TextOf(game), _setup.documents);
	}
	else
	{
		StopMenuSound();
	}
}

- (void)close
{
	ForgetMenuSound();
	WatchPads([] {});
	[_menu removeFromSuperview];
	_menu = nil;
}

- (menu::Host)host
{
	__weak Launcher* const me = self;
	menu::Host host;
	host.version = Version();
	host.credits = Credits();
	host.play = [me] { [me play]; };
	host.offerTest = [me] { [me offerTest]; };
	host.saveLog = [me] { [me saveLog]; };
	host.lookForUpdate = [me] { [me lookForUpdate]; };
	host.exportSave = [me] { [me exportSave]; };
	host.importSave = [me] { [me importSave]; };
	host.chooseFile = [me] { [me chooseIosVersion]; };
	host.chooseFolder = [me] { [me choosePcVersion]; };
	host.makeShortcut = [me] { [me offerShortcut]; };
	host.pad = [] { return PadNow(); };
	host.tryPadShake = TryPadShake;
	host.tryDeviceShake = TryDeviceShake;
	host.buttonPictures = [me](bool isWindows, std::function<void(const std::string&)> done)
	{ [me findButtonPictures:isWindows then:std::move(done)]; };
	return host;
}

- (void)tell:(const std::string&)title text:(const std::string&)text
{
	[_menu ask:{title, text, {Say("OK")}, {}}];
}

// ---- the game and the device's test

- (void)play
{
	if (![self canBegin])
	{
		return;
	}
	unsetenv("SASRT_TEST");
	const std::string settings = _options->Environment();
	const auto begin = _setup.begin;
	dispatch_async(dispatch_get_main_queue(), ^{ begin(settings, false); }); // (the start screen goes away by it)
}

- (bool)canBegin
{
	if (!_setup.canBegin)
	{
		[_menu ask:{Say("PLAY"), Say("The app closes now, as it needs a fresh start for that. Open it again to play."),
					   {Say("CLOSE"), Say("BACK")}, {[] { _exit(0); }}}];
		return false;
	}
	[self lookAtFiles];
	if (_menu.pages.GameFiles().game.empty())
	{
		_menu.pages.Show(menu::Page::kFiles);
		return false;
	}
	return true;
}

- (void)offerTest
{
	__weak Launcher* const me = self;
	[_menu ask:{Say("DEVICE TEST"),
				   Say("The device now drives by itself for about two minutes. Leave it alone for a moment. You can stop it with the "
					   "button at the top right."),
				   {Say("START"), Say("BACK")}, {[me] { [me checkBeforeTest]; }}}];
}

// A device that holds itself back would get a level that is too low; the player may go on all the same.
- (void)checkBeforeTest
{
	NSProcessInfo* const its = NSProcessInfo.processInfo;
	const bool isHot = its.thermalState >= NSProcessInfoThermalStateSerious;
	if (!its.isLowPowerModeEnabled && !isHot)
	{
		[self startTest];
		return;
	}
	__weak Launcher* const me = self;
	const std::string title = Say(isHot ? "YOUR DEVICE IS HOT" : "BATTERY SAVER IS ON");
	const std::string why =
		Say(isHot ? "That makes it slower, so the test would find a level that is too low. Let it cool down first."
				  : "It makes your device slower, so the test would find a level that is too low. Turn it off first.");
	[_menu ask:{title, why, {Say("START ANYWAY"), Say("LATER")}, {[me] { [me startTest]; }}}];
}

- (std::string)freshResult
{
	return _setup.files + "/test_new.txt";
}

- (void)startTest
{
	if (![self canBegin])
	{
		return;
	}
	const std::string result = [self freshResult];
	unlink(result.c_str());
	setenv("SASRT_TEST", result.c_str(), 1); // (not among the settings, as there are spaces in it)
	const std::string settings = _options->TestEnvironment() + kTestRace;
	const auto begin = _setup.begin;
	dispatch_async(dispatch_get_main_queue(), ^{ begin(settings, true); });
}

- (void)showResult:(bool)wasStopped
{
	_isAfterTest = true;
	_menu.pages.Show(menu::Page::kTest);
	if (wasStopped)
	{
		unlink([self freshResult].c_str());
	}
	else
	{
		[self takeResult];
	}
	[_menu renew];
}

// Tells what the test found that has just ended, or that ended the app.
- (void)takeResult
{
	__weak Launcher* const me = self;
	const std::string fresh = [self freshResult], written = ReadFile(fresh);
	if (written.find("wrong=") != std::string::npos)
	{
		unlink(fresh.c_str());
		[_menu ask:{Say("PICTURE NOT RIGHT"),
					   Say("The picture is not right on this device, and no other way to draw it helped.") + " " +
						   Say("Save the log, then you can report it on GitHub."),
					   {Say("SAVE LOG"), Say("LATER")}, {[me] { [me saveLog]; }}}];
		return;
	}
	const std::optional<menu::DeviceTest> test = menu::DeviceTest::Read(fresh);
	if (!test)
	{
		unlink(fresh.c_str());
		[_menu ask:{Say("TEST CRASHED"), Say("The test crashed before there was a result."), {Say("AGAIN"), Say("LATER")},
					   {[me] { [me checkBeforeTest]; }}}];
		return;
	}
	rename(fresh.c_str(), _options->TestResult().c_str());
	[self advise:*test];
}

- (void)advise:(const menu::DeviceTest&)test
{
	const bool hasCrashed = test.Failed() >= 0;
	const std::string title = Say(hasCrashed ? "TEST CRASHED" : "TEST DONE");
	std::string text;
	if (hasCrashed)
	{
		text = Say("The test crashed at %s, so that may be too heavy for this device.", {menu::Options::NameOf(test.Failed())});
	}
	const int best = test.BestLevel(*_options);
	if (best == _options->Level() || !test.CanHave(best))
	{
		if (hasCrashed)
		{
			[self tell:title text:text];
		}
		return;
	}
	const std::string name = menu::Options::NameOf(best);
	const int rate = test.RateOf(*_options, best, true);
	text += hasCrashed ? "\n\n" : "";
	text += rate < kSmooth
				? Say("%s fits this device best, but expect only about %s frames a second when it is hot.", {name, std::to_string(rate)})
				: Say("%s fits this device best. You can still change every level afterwards.", {name});
	menu::Options* const options = _options.get();
	[_menu ask:{title, text, {Say("CHOOSE %s", {name}), Say("SEE RESULT")}, {[options, best] { options->ChooseLevel(best); }}}];
}

// ---- what the app says by itself when it is opened

- (void)offerAtStart
{
	if (!_menu || _isAfterTest || _menu.pages.IsAsking())
	{
		return;
	}
	const Trouble trouble = TroubleWatch(_setup.files, _setup.documents + "/run.log").Take(Version());
	if (!access([self freshResult].c_str(), F_OK)) // (the app ended during a test)
	{
		_menu.pages.Show(menu::Page::kTest);
		[self takeResult];
		[_menu renew];
	}
	else if (trouble != Trouble::kNone)
	{
		[self tellTrouble:trouble];
	}
	else if (!_options->WasTestOffered() && !menu::DeviceTest::Read(_options->TestResult()))
	{
		[self offerFirstTest];
	}
	else
	{
		__weak Launcher* const me = self;
		ReadPage(kUpdates, [me](id page) { [me offerQuietly:page]; });
	}
}

- (void)offerFirstTest
{
	_options->SetTestOffered();
	__weak Launcher* const me = self;
	[_menu ask:{Say("WHICH LEVEL FITS?"),
				   Say("Let your device drive a race for about two minutes. After that you see which level fits it. You can also do "
					   "this later, at Settings."),
				   {Say("START TEST"), Say("LATER")}, {[me] { [me checkBeforeTest]; }}}];
}

- (void)tellTrouble:(Trouble)trouble
{
	if (trouble == Trouble::kMemory)
	{
		[self tell:Say("THE GAME WAS CLOSED")
			  text:Say("iOS closed the game, most likely because the memory was full. Close other apps first, or choose a lower level.")];
		return;
	}
	const std::string what = Say(
		trouble == Trouble::kNoPicture ? "The game had no picture last time." : "The game crashed or froze last time.");
	__weak Launcher* const me = self;
	[_menu ask:{Say("SOMETHING WENT WRONG"), what + " " + Say("Save the log, then you can report it on GitHub."),
				   {Say("SAVE LOG"), Say("LATER")}, {[me] { [me saveLog]; }}}];
}

// ---- the log, and a report with it

- (void)saveLog
{
	const RunLogs logs(_setup.documents);
	if (!logs.AreThere())
	{
		[self tell:Say("SAVE LOG") text:Say("There is no log yet. Start the game first.")];
		return;
	}
	NSString* const file = [NSTemporaryDirectory() stringByAppendingPathComponent:@"run.log"];
	WriteFile(TextOf(file), logs.Together(Version()));
	__weak Launcher* const me = self;
	PickPlaceFor(_controller, [NSURL fileURLWithPath:file], [me](NSURL*) { [me offerReport]; });
}

- (void)offerReport
{
	__weak Launcher* const me = self;
	[_menu ask:{Say("SAVE LOG"), Say("The log is saved. Add that file to your report on GitHub."),
				   {Say("REPORT A PROBLEM"), Say("OK")}, {[me] { [me beginReport]; }}}];
}

// Asks with only a way back, as long as something is read; the answer comes when the player hasn't gone back meanwhile.
- (void)read:(const std::string&)page asking:(const menu::Question&)question then:(std::function<void(id)>)then
{
	const int looking = [_menu ask:question];
	__weak MenuView* const menu = _menu;
	ReadPage(page,
		[menu, looking, then](id read)
		{
			if ([menu close:looking])
			{
				then(read);
			}
		});
}

- (menu::Question)looking
{
	return {Say("REPORT A PROBLEM"), Say("Looking whether this problem is known..."), {Say("BACK")}, {}};
}

// A newer version may solve it; else it may be known already. Without internet it goes straight on to the form.
- (void)beginReport
{
	__weak Launcher* const me = self;
	[self read:kUpdates
		asking:[self looking]
		  then:[me](id page)
		  {
			  const std::optional<Release> release = NewerRelease(page, Version());
			  if (!release)
			  {
				  [me lookForKnown];
				  return;
			  }
			  [me askFor:{Say("NEW VERSION %s", {release->version}),
							 Say("Your problem may be solved in the new version. Try that one first."),
							 {Say("UPDATE"), Say("REPORT ANYWAY"), Say("BACK")},
							 {[its = *release] { OpenPage(its.page); }, [me] { [me lookForKnown]; }}}];
		  }];
}

- (void)askFor:(const menu::Question&)question
{
	[_menu ask:question];
}

- (void)lookForKnown
{
	__weak Launcher* const me = self;
	[self read:kKnown
		asking:[self looking]
		  then:[me](id list) { [me askAbout:KnownProblemsOf(list, NameOfChip(), menu::CodeOfLanguage()) from:0]; }];
}

// One after another; the form is for who has none of them.
- (void)askAbout:(std::vector<KnownProblem>)known from:(size_t)index
{
	if (index == known.size())
	{
		[self openForm];
		return;
	}
	const KnownProblem& problem = known[index];
	const std::string text = Say("Other players with the same graphics chip have this:") + "\n\n" + problem.what + "\n\n" +
							 Say("Is this your problem too? Then add your log to that report.");
	const std::string page = kReports + "/" + std::to_string(problem.issue);
	__weak Launcher* const me = self;
	[_menu ask:{Say("KNOWN PROBLEM"), text, {Say("YES"), Say("NO"), Say("BACK")},
				   {[page] { OpenPage(page); }, [me, known, index] { [me askAbout:known from:index + 1]; }}}];
}

// The player sees what is filled in, and sends it. The names are those of .github/ISSUE_TEMPLATE/bug_report.yml.
- (void)openForm
{
	NSURLComponents* const form = [NSURLComponents componentsWithString:@((kReports + "/new").c_str())];
	const std::string device = "Apple " + NameOfDevice() + ", iOS " + TextOf(UIDevice.currentDevice.systemVersion);
	form.queryItems = @[
		[NSURLQueryItem queryItemWithName:@"template" value:@"bug_report.yml"],
		[NSURLQueryItem queryItemWithName:@"phone" value:@(device.c_str())],
		[NSURLQueryItem queryItemWithName:@"version" value:@(Version().c_str())],
		[NSURLQueryItem queryItemWithName:@"title" value:@((NameOfChip() + ", iOS: ").c_str())],
	];
	OpenPage(TextOf(form.URL.absoluteString));
}

// ---- new versions

- (void)lookForUpdate
{
	__weak Launcher* const me = self;
	[self read:kUpdates
		asking:{Say("UPDATES"), Say("Looking for a new version..."), {Say("BACK")}, {}}
		  then:[me](id page)
		  {
			  const std::optional<Release> release = NewerRelease(page, Version());
			  if (release)
			  {
				  [me offerRelease:*release];
				  return;
			  }
			  [me tell:Say("UPDATES")
				  text:page ? Say("You have the newest version: %s.", {Version()})
							: Say("Could not look for updates. Is your device connected to the internet?")];
		  }];
}

- (void)offerQuietly:(id)page
{
	const std::optional<Release> release = NewerRelease(page, Version());
	if (release && _menu && !_menu.pages.IsAsking() && _menu.pages.Current() == menu::Page::kHome)
	{
		[self offerRelease:*release];
	}
}

- (void)offerRelease:(const Release&)release
{
	constexpr size_t kLongestNews = 260;
	std::string news = release.news;
	if (news.size() > kLongestNews)
	{
		news = news.substr(0, news.rfind('\n', kLongestNews)) + "\n...";
	}
	const std::string text = (news.empty() ? "" : Say("What is new") + ":\n" + news + "\n\n") +
							 Say("Get it on the page that opens. Your files, progress and settings stay when it is put over this one.");
	const std::string page = release.page;
	[_menu ask:{Say("NEW VERSION %s", {release.version}), text, {Say("UPDATE"), Say("LATER")}, {[page] { OpenPage(page); }}}];
}

// ---- the player's progress

- (void)exportSave
{
	const SaveFile save(_setup.files);
	if (!save.IsThere())
	{
		[self tell:Say("EXPORT SAVE") text:Say("There is no progress on this device yet.")];
		return;
	}
	__weak Launcher* const me = self;
	PickPlaceFor(_controller, [NSURL fileURLWithPath:@(save.Path().c_str())],
		[me](NSURL*)
		{
			[me tell:Say("EXPORT SAVE")
				text:Say("Your progress is in the file. Load it on another device with LOAD SAVE.")];
		});
}

- (void)importSave
{
	__weak Launcher* const me = self;
	if (!SaveFile(_setup.files).HasPrevious())
	{
		[self chooseSave];
		return;
	}
	[_menu ask:{Say("LOAD SAVE"), Say("Choose a file, or go back to the progress you had before you last loaded one."),
				   {Say("CHOOSE FILE"), Say("GET PREVIOUS ONE BACK"), Say("BACK")},
				   {[me] { [me chooseSave]; }, [me] { [me replaceSaveBy:""]; }}}];
}

- (void)chooseSave
{
	__weak Launcher* const me = self;
	PickFile(_controller,
		[me](NSURL* chosen)
		{
			const bool isGuarded = [chosen startAccessingSecurityScopedResource];
			const std::string data = ReadFile(TextOf(chosen.path));
			if (isGuarded)
			{
				[chosen stopAccessingSecurityScopedResource];
			}
			[me offerSave:data];
		});
}

- (void)offerSave:(const std::string&)data
{
	if (!SaveFile::IsGood(data))
	{
		[self tell:Say("LOAD SAVE")
			  text:Say("This file is not a save of this game, or it is damaged. A save is called %s.", {SaveFile::kName})];
		return;
	}
	if (!SaveFile(_setup.files).IsThere())
	{
		[self replaceSaveBy:data];
		return;
	}
	__weak Launcher* const me = self;
	[_menu ask:{Say("LOAD SAVE"),
				   Say("This takes the place of the progress on this device. You can get that back later with the same button."),
				   {Say("LOAD"), Say("BACK")}, {[me, data] { [me replaceSaveBy:data]; }}}];
}

// By the previous one when there is no data.
- (void)replaceSaveBy:(const std::string&)data
{
	const SaveFile save(_setup.files);
	const bool isDone = data.empty() ? save.RestorePrevious() : save.ReplaceBy(data);
	[self tell:Say("LOAD SAVE")
		  text:isDone ? Say("Your progress is loaded. It is there when you start the game.")
					  : Say("That did not work: %s", {SaveFile::kName})];
}

// ---- the game's files

- (void)lookAtFiles
{
	menu::Files& files = _menu.pages.GameFiles();
	NSString* const game = FindGame();
	const std::string problem = game ? GameProblem(game) : "";
	files.game = problem.empty() ? TextOf(game) : "";
	if (!problem.empty())
	{
		files.problem = problem;
	}
	files.hasIos = HasTouchScreens(_setup.files);
	[_menu renew];
}

- (void)finishFiles:(const std::string&)problem
{
	menu::Files& files = _menu.pages.GameFiles();
	files.busy.clear();
	files.problem = problem;
	[self lookAtFiles];
	if (problem.empty())
	{
		[self offerNewShortcut];
	}
}

// ---- the game's icon, on a shortcut

- (PlayerIcon)icon
{
	KeepIosIcon(_setup.documents, _setup.files);
	return FindPlayerIcon(_setup.files, TextOf(FindGame()));
}

- (void)offerShortcut
{
	const PlayerIcon icon = [self icon];
	if (!icon.image)
	{
		[self tell:Say("HOME SCREEN ICON") text:Say("There is no icon in your version of the game.")];
		return;
	}
	const std::string about = Say("Puts a shortcut on your home screen, with the icon of your own version of the game");
	__weak Launcher* const me = self;
	[_menu ask:{Say("HOME SCREEN ICON"),
				   Say("A shortcut with the game's own icon comes on your home screen. Allow the download in Safari. Then open "
					   "Settings, tap Profile Downloaded, and Install."),
				   {Say("MAKE SHORTCUT"), Say("LATER")},
				   {[me, icon, about]
					   {
						   if (!OfferShortcut(icon.image, about))
						   {
							   [me tell:Say("HOME SCREEN ICON") text:Say("That did not work: %s", {""})];
						   }
					   }}}];
}

// Once for each of the two that the player's copies can have: when an iOS version comes later, its icon is another one.
- (void)offerNewShortcut
{
	const PlayerIcon icon = [self icon];
	const std::string offered = _setup.files + (icon.isOfIos ? "/shortcut_ios" : "/shortcut_pc");
	if (icon.image && access(offered.c_str(), F_OK))
	{
		WriteFile(offered, "yes");
		[self offerShortcut];
	}
}

- (void)choosePcVersion
{
	if (!_menu.pages.GameFiles().busy.empty())
	{
		return;
	}
	__weak Launcher* const me = self;
	PickFolder(_controller,
		[me](NSURL* chosen)
		{
			TakeGame(chosen, [me](int64_t done, int64_t of) { [me tellCopied:done of:of]; },
				[me](const std::string& problem) { [me finishFiles:problem]; });
		});
}

- (void)tellCopied:(int64_t)done of:(int64_t)of
{
	_menu.pages.GameFiles().problem.clear();
	_menu.pages.GameFiles().busy =
		Say("%s   %s of %s MB", {Say("PC VERSION"), std::to_string(done >> 20), std::to_string(of >> 20)});
	[_menu renew];
}

- (void)chooseIosVersion
{
	const menu::Files& files = _menu.pages.GameFiles();
	if (!files.busy.empty() || files.game.empty()) // (it can't be read without the PC version)
	{
		return;
	}
	__weak Launcher* const me = self;
	PickFile(_controller, [me](NSURL* chosen) { [me takeIosVersion:chosen]; });
}

- (void)takeIosVersion:(NSURL*)chosen
{
	_menu.pages.GameFiles().problem.clear();
	_menu.pages.GameFiles().busy = Say("Reading the iOS version");
	[_menu renew];
	const bool isGuarded = [chosen startAccessingSecurityScopedResource];
	const std::string files = _setup.files, data = TextOf([FindGame() stringByAppendingPathComponent:@"Data"]);
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		const Taken taken = MakeTouchScreens(TextOf(chosen.path), data, files);
		if (isGuarded)
		{
			[chosen stopAccessingSecurityScopedResource];
		}
		dispatch_async(dispatch_get_main_queue(), ^{ [self finishIosVersion:taken]; });
	});
}

- (void)finishIosVersion:(Taken)taken
{
	_options->SetHasTouchScreens(HasTouchScreens(_setup.files));
	switch (taken)
	{
	case Taken::kYes:
		[self finishFiles:""];
		break;
	case Taken::kNoButtons:
		[self finishFiles:Say("This iOS version does not have the buttons that the app knows, so you get the Windows ones. "
							  "Choose iOS version 2.0 for the iOS buttons.")];
		break;
	case Taken::kNotIt:
		[self finishFiles:Say("This is not the PC version or the iOS version of Sonic & All-Stars Racing Transformed.")];
		break;
	}
}

- (void)findButtonPictures:(bool)isWindows then:(std::function<void(const std::string&)>)done
{
	const std::string files = _setup.files, data = TextOf([FindGame() stringByAppendingPathComponent:@"Data"]);
	__weak MenuView* const menu = _menu;
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		const std::string folder = ButtonPictures(data, files, isWindows);
		dispatch_async(dispatch_get_main_queue(), ^{
			if (menu)
			{
				done(folder);
				[menu renew];
			}
		});
	});
}

@end
