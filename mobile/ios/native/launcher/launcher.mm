#include "launcher/launcher.h"
#include "files/disk.h"
#include "files/game_files.h"
#include "files/ios_version.h"
#include "files/made_art.h"
#include "guest.h"
#include "launcher/file_picker.h"
#include "launcher/home_shortcut.h"
#include "launcher/player_icon.h"
#include "launcher/run_logs.h"
#include "launcher/save_file.h"
#include "launcher/trouble.h"
#include "launcher/typing.h"
#include "launcher/web.h"
#include "local_network.h"
#include "menu/device_test.h"
#include "menu/words.h"
#include "menu_view.h"
#include "mods/mods.h"
#include "pads.h"
#include "sound/menu_sound.h"
#include <cmath>
#include <optional>
#include <unistd.h>

using menu::Say;

namespace
{
#include "builders.inl" // kGitHub and kServer

	const std::string kReports = std::string("https://github.com/") + kGitHub + "/issues";
	const std::string kUpdates = std::string("https://api.github.com/repos/") + kGitHub + "/releases/latest";
	const std::string kKnown =
		std::string("https://raw.githubusercontent.com/") + kGitHub + "/main/mobile/known_problems.json";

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

	std::string CountryOfDevice()
	{
		NSString* const country = NSLocale.currentLocale.countryCode;
		return country.length == 2 ? TextOf(country) : ""; // (it can be a part of the world, as a number)
	}

	menu::Device DeviceOf(UIView* view, const std::string& files)
	{
		const CGSize size = view.bounds.size;
		const double scale = (view.window.screen ?: UIScreen.mainScreen).nativeScale;
		return {int(std::lround(size.width * scale)), int(std::lround(size.height * scale)), LanguageOfDevice(),
			HasTouchScreens(files), CanDeviceShake(), int((view.window.screen ?: UIScreen.mainScreen).maximumFramesPerSecond), CountryOfDevice(), kServer};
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
	std::shared_ptr<files::GameFiles> _files; // (the copying has it as well)
	MenuView* _menu;
	bool _isAfterTest;
	bool _hasUpdate; // there is a newer version of the app
	std::shared_ptr<mods::Mods> _mods;
}

- (instancetype)initOver:(UIViewController*)controller setup:(const LauncherSetup&)setup
{
	if (!(self = [super init]))
	{
		return nil;
	}
	_controller = controller;
	_setup = setup;
	_files = std::make_shared<files::GameFiles>(setup.documents, setup.files);
	_files->LookForPutThere();
	if (![self makeMenu])
	{
		return nil;
	}
	__weak Launcher* const weakSelf = self;
	WatchPads([weakSelf] { [weakSelf padChanged]; });
	[self setInFront:true];
	ReadPage(kUpdates, [weakSelf](id page) { [weakSelf noteUpdate:NewerRelease(page, Version()) isQuiet:true]; });
	if (_files->IsReady() && !_files->IsIosChosen())
	{
		After(1.5, ^{ [weakSelf offerNewShortcut]; }); // (when the logo has come in)
	}
	else
	{
		[self beginWithFiles];
	}
	return self;
}

// The start screen for what there is of the game now. False: its pictures can't be read.
- (bool)makeMenu
{
	const std::string pictures = HasMenuPictures(_setup.files) ? MenuPictures(_setup.files) : "";
	[self findMods];
	auto options = std::make_unique<menu::Options>(_setup.files, DeviceOf(_controller.view, _setup.files));
	MenuView* fresh;
	try
	{
		fresh = [[MenuView alloc] initOver:_controller.view pictures:pictures options:*options host:[self host]];
	}
	catch (const std::exception& error)
	{
		Log("no start screen: %s", error.what());
		return false;
	}
	[_menu removeFromSuperview];
	_menu = fresh;
	_options = std::move(options); // (the one before belonged to the screen before)
	[_controller.view addSubview:_menu];
	_menu.pages.Now().hasUpdate = _hasUpdate;
	[self renewFiles];
	return true;
}

- (void)padChanged
{
	[_menu padChanged];
}

- (void)setInFront:(bool)isInFront
{
	const std::string folder = _files->Folder();
	if (!isInFront || !files::IsThere(folder + "/Data/sound/SoundBanks.pck") ||
		!files::IsThere(folder + "/Data/sound/StreamsMulti.pck") || (!_files->IsComplete() && !_menu.pages.IsCopying()))
	{
		StopMenuSound();
	}
	else
	{
		StartMenuSound(folder, _setup.documents);
	}
	if (isInFront)
	{
		[self lookForPutThere];
	}
}

- (void)close
{
	ForgetMenuSound();
	WatchPads([] {});
	_mods->Tell([] {}, [](mods::ModPointer) {});
	_mods->ForgetPictures(); // (the game wants that memory)
	[_menu removeFromSuperview];
	_menu = nil;
}

- (menu::Host)host
{
	__weak Launcher* const me = self;
	const std::weak_ptr<files::GameFiles> gameFiles = _files;
	menu::Host host;
	host.version = Version();
	host.credits = Credits();
	host.play = [me] { [me play]; };
	host.offerTest = [me] { [me offerTest]; };
	host.saveLog = [me] { [me saveLog]; };
	host.lookForUpdate = [me] { [me lookForUpdate]; };
	host.exportSave = [me] { [me exportSave]; };
	host.importSave = [me] { [me importSave]; };
	host.deleteSave = [me] { [me offerToDeleteSave]; };
	host.chooseFile = [me] { [me choose:false]; };
	host.chooseFolder = [me] { [me choose:true]; };
	host.copyFiles = [me] { [me copyFiles]; };
	host.setDeletesCopies = [me](bool deletes) { [me setDeletesCopies:deletes]; };
	host.files.hasSpeech = [gameFiles](int language)
	{
		const auto game = gameFiles.lock();
		return game && game->HasSpeech(language);
	};
	host.makeShortcut = [me] { [me offerShortcut]; };
	host.mods = _mods;
	host.searchMods = [me] { [me searchMods]; };
	host.chooseName = [me] { [me chooseName]; };
	host.joinFriend = [me] { [me joinFriend]; };
	host.choseWay = [me] { [me askForNetwork]; };
	host.tellRival = [me](const mods::Mod& mod) { [me tellRival:mod]; };
	host.openPage = OpenPage;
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
	[self playWith:""];
}

// more: settings for this start alone.
- (void)playWith:(const std::string&)more
{
	if (![self canBegin])
	{
		return;
	}
	[self askForNetwork];
	unsetenv("SASRT_TEST");
	const std::string settings = more + _options->Environment() + _mods->library.Environment();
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
	if (!_files->IsReady())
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
	if (test.SteadyRate(best) > 60)
	{
		text += "\n\n" + Say("It also keeps to %s frames a second there. You choose that at Settings.",
							 {std::to_string(test.SteadyRate(best))});
	}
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
				  [me noteUpdate:release isQuiet:false];
				  return;
			  }
			  [me tell:Say("UPDATES")
				  text:page ? Say("You have the newest version: %s.", {Version()})
							: Say("Could not look for updates. Is your device connected to the internet?")];
		  }];
}

// The start screen shows from now on that there is one. isQuiet: the player didn't ask, so it comes after what else is asked, and only
// when the start screen itself is there.
- (void)noteUpdate:(std::optional<Release>)release isQuiet:(bool)isQuiet
{
	if (!release || !_menu)
	{
		return;
	}
	_hasUpdate = _menu.pages.Now().hasUpdate = true;
	[_menu renewProgress];
	if (isQuiet)
	{
		const Release kept = *release;
		__weak Launcher* const me = self;
		After(3, ^{ [me offerOnceFree:kept]; }); // (what the app says by itself comes first)
		return;
	}
	[self offerRelease:*release];
}

- (void)offerOnceFree:(const Release&)release
{
	if (_menu.pages.IsAsking())
	{
		const Release kept = release;
		__weak Launcher* const me = self;
		After(1, ^{ [me offerOnceFree:kept]; });
	}
	else if (_menu && _menu.pages.Current() == menu::Page::kHome)
	{
		[self offerRelease:release];
	}
}

- (void)offerRelease:(const Release&)release
{
	constexpr size_t kLongestNews = 260;
	std::string news = release.news;
	if (news.size() > kLongestNews)
	{
		// (as many whole lines as there is room for; of a first line that is too long, whole words)
		const size_t line = news.rfind('\n', kLongestNews), word = news.rfind(' ', kLongestNews);
		news = line != std::string::npos && line ? news.substr(0, line) + "\n..."
												 : news.substr(0, word == std::string::npos ? kLongestNews : word) + "...";
	}
	const std::string text = (news.empty() ? "" : Say("What is new") + ":\n" + news + "\n\n") +
							 Say("Get it on the page that opens. Your files, progress and settings stay when it is put over this one.");
	const std::string page = release.page;
	[_menu ask:{Say("NEW VERSION %s", {release.version}), text, {Say("UPDATE"), Say("LATER")}, {[page] { OpenPage(page); }}}];
}

// ---- the mods

// Those of the game's folder. They stay when the start screen goes, as one can still be coming in then.
- (void)findMods
{
	static std::shared_ptr<mods::Mods> s_mods;
	if (!s_mods || s_mods->gameFolder != _files->Folder())
	{
		s_mods = std::make_shared<mods::Mods>(_files->Folder(), _setup.files);
	}
	_mods = s_mods;
	__weak Launcher* const me = self;
	_mods->Tell([me] { [me modsChanged]; }, [me](mods::ModPointer mod) { [me tellRival:*mod]; });
}

- (void)modsChanged
{
	const menu::Page page = _menu.pages.Current();
	if (page == menu::Page::kMods || page == menu::Page::kMod)
	{
		[_menu renew];
	}
	[self keepScreenOn:_mods->Fetching() || [self isBusyWithFiles]]; // (iOS would stop it with the screen)
}

- (void)searchMods
{
	__weak Launcher* const me = self;
	AskToType(_menu, {Say("SEARCH"), _mods->Search(), UIReturnKeySearch, {Say("SEARCH"), Say("ALL MODS"), Say("BACK")},
						 {[me](const std::string& text) { [me search:text]; }, [me](const std::string&) { [me search:""]; }}});
}

- (void)search:(const std::string&)text
{
	_menu.pages.Show(menu::Page::kMods);
	_mods->SetSearch(text);
}

- (void)tellRival:(const mods::Mod&)mod
{
	const mods::ModPointer rival = _mods->library.IsOn(mod) ? _mods->library.RivalOf(mod) : nullptr;
	if (rival)
	{
		const menu::Letters& letters = _menu.pages.TextLetters();
		[self tell:Say("THE SAME FILES")
			  text:Say("%s changes some of the same files as %s. The one that you turned on last counts.",
					   {letters.Known(mod.name), letters.Known(rival->name)})];
	}
}

// ---- racing together

- (void)askForNetwork
{
	if (_options->online.IsByWifi())
	{
		AskForLocalNetwork();
	}
}

- (void)chooseName
{
	menu::Online* const online = &_options->online;
	__weak MenuView* const menu = _menu;
	AskToType(_menu, {Say("YOUR NAME"), online->Name(), UIReturnKeyDone, {Say("OK"), Say("BACK")},
						 {[online, menu](const std::string& name)
							 {
								 online->SetName(name);
								 [menu renew];
							 }}});
}

- (void)joinFriend
{
	if (!_options->online.IsOn())
	{
		[self tell:Say("FRIEND'S CODE")
			  text:Say("Choose Wi-Fi or Internet at Play together first, the same as your friend.")];
		return;
	}
	[self askForCode:""];
}

// now: what is there already. (Nothing can be pasted into the field itself, as it isn't seen.)
- (void)askForCode:(const std::string&)now
{
	__weak Launcher* const me = self;
	AskToType(_menu, {Say("FRIEND'S CODE"), now, UIReturnKeyGo, {Say("PLAY"), Say("PASTE"), Say("BACK")},
						 {[me](const std::string& typed) { [me goToFriend:typed]; },
							 [me](const std::string& typed) { [me pasteCodeOver:typed]; }}});
}

- (void)pasteCodeOver:(const std::string&)typed
{
	const std::string copied = TextOf(UIPasteboard.generalPasteboard.string), code = menu::Online::CodeIn(copied);
	[self askForCode:code.empty() ? typed : code];
}

- (void)goToFriend:(const std::string&)typed
{
	const std::string code = menu::Online::CodeIn(typed);
	if (code.empty())
	{
		[self tell:Say("FRIEND'S CODE")
			  text:Say("A code has %s letters and digits.", {std::to_string(menu::Online::kCodeLength)})];
		return;
	}
	[self playWith:menu::Online::EnvironmentFor(code)];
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
	[_menu ask:{Say("LOAD SAVE"), Say("Choose a file, or get back the progress that you last replaced or deleted."),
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

- (void)offerToDeleteSave
{
	if (!SaveFile(_setup.files).IsAnyThere())
	{
		[self tell:Say("DELETE SAVE") text:Say("There is no progress on this device yet.")];
		return;
	}
	__weak Launcher* const me = self;
	[_menu ask:{Say("DELETE YOUR SAVE?"),
				   Say("You start the game from the beginning. LOAD SAVE can bring back the last save that you deleted."),
				   {Say("DELETE"), Say("KEEP IT")}, {[me] { [me deleteSave]; }}}];
}

- (void)deleteSave
{
	const bool isDone = SaveFile(_setup.files).Delete();
	[self tell:Say("DELETE SAVE")
		  text:isDone ? Say("Your progress is deleted. The game starts from the beginning.")
					  : Say("That did not work: %s", {SaveFile::kName})];
}

// ---- the game's files: looked at and copied on a thread of their own, while the start screen shows how it goes

- (void)renewFiles
{
	menu::Files& shown = _menu.pages.GameFiles();
	shown.isReady = _files->IsReady();
	shown.hasPc = _files->IsComplete();
	shown.hasIos = files::HasIosVersion(_setup.files);
	shown.lacksTouch = LacksTouchScreens(_setup.files);
	shown.isPcChosen = _files->IsPcChosen();
	shown.isIosChosen = _files->IsIosChosen();
	shown.canCopy = _files->CanCopy();
	shown.deletesCopies = _files->deletesCopies;
	[_menu renew];
}

- (bool)isBusyWithFiles
{
	return _menu.pages.IsCopying() || !_menu.pages.Now().looking.empty();
}

// When they aren't ready at the start: with all that is needed there, the app makes of it what it wants by itself.
- (void)beginWithFiles
{
	_menu.pages.Show(menu::Page::kFiles);
	_menu.pages.Now().problem = _files->Problem();
	[_menu renew];
	if (_files->IsComplete())
	{
		[self copyFiles];
	}
}

// What the player put in the app's documents while it was away.
- (void)lookForPutThere
{
	if (_files->IsReady() || [self isBusyWithFiles] || _files->IsPcChosen() || _files->IsIosChosen())
	{
		return;
	}
	const auto fresh = std::make_shared<files::GameFiles>(_setup.documents, _setup.files);
	if (fresh->IsComplete())
	{
		_files = fresh;
		_files->LookForPutThere();
		[self makeMenu];
		[self beginWithFiles];
	}
}

- (void)choose:(bool)folder
{
	if ([self isBusyWithFiles])
	{
		return;
	}
	__weak Launcher* const me = self;
	const auto look = [me, folder](NSURL* chosen) { [me lookAt:chosen isFolder:folder]; };
	folder ? PickFolder(_controller, look) : PickFile(_controller, look);
}

// Sees whether this is one of the two versions of the game.
- (void)lookAt:(NSURL*)chosen isFolder:(bool)isFolder
{
	if ([self isBusyWithFiles])
	{
		return;
	}
	menu::Status& status = _menu.pages.Now();
	status.problem.clear();
	status.looking = Say("Looking at what you chose...");
	_menu.pages.Show(menu::Page::kFiles);
	[_menu renew];
	[self keepScreenOn:true];
	const bool isGuarded = [chosen startAccessingSecurityScopedResource];
	const std::shared_ptr<void> access(nullptr,
		[chosen, isGuarded](void*)
		{
			if (isGuarded)
			{
				[chosen stopAccessingSecurityScopedResource];
			}
		});
	const std::shared_ptr<files::GameFiles> game = _files;
	const std::string path = TextOf(chosen.path);
	__weak Launcher* const me = self;
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		const std::string problem = game->Look(path, isFolder, access);
		dispatch_async(dispatch_get_main_queue(), ^{ [me finishLooking:problem]; });
	});
}

- (void)finishLooking:(const std::string&)problem
{
	[self keepScreenOn:false];
	_menu.pages.Now().looking.clear();
	_menu.pages.Now().problem = problem;
	[self renewFiles];
}

- (void)setDeletesCopies:(bool)deletes
{
	_files->deletesCopies = deletes;
	[self renewFiles];
}

- (void)keepScreenOn:(bool)on
{
	UIApplication.sharedApplication.idleTimerDisabled = on || getenv("SASRT_MENUTAPS");
}

- (void)copyFiles
{
	if ([self isBusyWithFiles])
	{
		return;
	}
	menu::Status& status = _menu.pages.Now();
	status.problem.clear();
	status.copied = 0;
	status.copying = Say("Getting ready...");
	_menu.pages.Show(menu::Page::kFiles);
	[_menu renew];
	[self keepScreenOn:true];
	const std::shared_ptr<files::GameFiles> game = _files;
	__weak Launcher* const me = self;
	const auto onScreen = [](dispatch_block_t then) { dispatch_async(dispatch_get_main_queue(), then); };
	const files::Progress progress = {
		[me, onScreen](const std::string& what, int64_t bytes, int64_t of)
		{
			const std::string kept = what; // (a block would only keep the reference)
			onScreen(^{ [me show:kept bytes:bytes of:of]; });
		},
		[me, onScreen] { onScreen(^{ [me takeOnLook]; }); }, [me, onScreen] { onScreen(^{ [me setInFront:true]; }); }};
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		const std::string problem = game->Take(progress);
		onScreen(^{ [me finishCopying:problem]; });
	});
}

- (void)show:(const std::string&)what bytes:(int64_t)bytes of:(int64_t)of
{
	menu::Status& status = _menu.pages.Now();
	status.copying = of > 0 ? Say("%s   %s of %s MB", {what, std::to_string(bytes >> 20), std::to_string(of >> 20)}) : what;
	status.copied = of > 0 ? float(double(bytes) / double(of)) : 1;
	[_menu renewProgress];
}

// The game's own pictures and letters are there: the same screen again, now with those.
- (void)takeOnLook
{
	if (!_menu.pages.IsPlain())
	{
		return;
	}
	const menu::Status status = _menu.pages.Now();
	if ([self makeMenu])
	{
		_menu.pages.Now() = status;
		_menu.pages.Show(menu::Page::kFiles);
		[_menu renew];
	}
}

- (void)finishCopying:(const std::string&)problem
{
	menu::SlotMachine& slotMachine = _menu.pages.slotMachine;
	if (slotMachine.CloseAndIsBusy())
	{
		__weak Launcher* const me = self;
		const std::string kept = problem;
		After(.05, ^{ [me finishCopying:kept]; }); // (the last coin gets its turn)
		return;
	}
	[self keepScreenOn:false];
	slotMachine.Leave();
	_menu.pages.Now().copying.clear();
	if (!problem.empty())
	{
		_menu.pages.Now().problem = problem;
		[self renewFiles];
		[_menu rest];
		return;
	}
	[self makeMenu]; // (with all that was made of the files)
	if (LacksTouchScreens(_setup.files)) // (that page says so)
	{
		_menu.pages.Show(menu::Page::kFiles);
		[_menu renew];
	}
	[_menu rest];
	__weak Launcher* const me = self;
	After(1.5, ^{ [me offerNewShortcut]; });
}

// ---- the game's icon, on a shortcut

- (PlayerIcon)icon
{
	return FindPlayerIcon(_setup.files, _files->IsComplete() ? _files->Folder() : "");
}

- (void)offerShortcut
{
	[self offerShortcutThen:nil];
}

// then: when the player has answered.
- (void)offerShortcutThen:(dispatch_block_t)then
{
	const PlayerIcon icon = [self icon];
	if (!icon.image)
	{
		[self tell:Say("HOME SCREEN ICON") text:Say("There is no icon in your version of the game.")];
		return;
	}
	const std::string about = Say("Puts a shortcut on your home screen, with the icon of your own version of the game");
	__weak Launcher* const me = self;
	const auto goOn = [then]
	{
		if (then)
		{
			then();
		}
	};
	[_menu ask:{Say("HOME SCREEN ICON"),
				   Say("A shortcut with the game's own icon comes on your home screen. Allow the download in Safari. Then open "
					   "Settings, tap Profile Downloaded, and Install."),
				   {Say("MAKE SHORTCUT"), Say("LATER")},
				   {[me, icon, about, goOn]
					   {
						   if (!OfferShortcut(icon.image, about))
						   {
							   [me tell:Say("HOME SCREEN ICON") text:Say("That did not work: %s", {""})];
							   return;
						   }
						   goOn();
					   },
					   goOn}}];
}

// Once for each of the two that the player's copies can have: when an iOS version comes later, its icon is another one. After it
// comes what the app says by itself at its start.
- (void)offerNewShortcut
{
	__weak Launcher* const me = self;
	const PlayerIcon icon = [self icon];
	const std::string offered = _setup.files + (icon.isOfIos ? "/shortcut_ios" : "/shortcut_pc");
	if (!_menu || _isAfterTest || _menu.pages.IsAsking() || !icon.image || files::IsThere(offered))
	{
		[self offerAtStart];
		return;
	}
	WriteFile(offered, "yes");
	[self offerShortcutThen:^{ After(.3, ^{ [me offerAtStart]; }); }];
}

- (void)findButtonPictures:(bool)isWindows then:(std::function<void(const std::string&)>)done
{
	const std::string appFolder = _setup.files, data = _files->Data();
	__weak MenuView* const menu = _menu;
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		const std::string folder = ButtonPictures(data, appFolder, isWindows);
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
