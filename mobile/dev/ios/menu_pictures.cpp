// Draws the pages of the iOS app's start screen to pictures, on a Mac: menu_pictures.py builds it and tells how to
// use it.
#include "files/mod_unpacker.h"
#include "menu/pages.h"
#include "menu/words.h"
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace
{
	const int kScale = 2; // pixels in one of the screen's points

	std::string ReadText(const std::string& path)
	{
		std::ifstream file(path);
		return {std::istreambuf_iterator<char>(file), {}};
	}

	void Save(CGContextRef context, const std::string& path)
	{
		const CGImageRef image = CGBitmapContextCreateImage(context);
		const CFURLRef url = CFURLCreateFromFileSystemRepresentation(
			nullptr, reinterpret_cast<const UInt8*>(path.c_str()), CFIndex(path.size()), false);
		const CGImageDestinationRef file = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
		CGImageDestinationAddImage(file, image, nullptr);
		CGImageDestinationFinalize(file);
		CFRelease(file);
		CFRelease(url);
		CGImageRelease(image);
	}

	// As the app has it: the background, the page, and in its place the list, scrolled down so far.
	struct Drawing
	{
		menu::Parts& parts;
		menu::Pages& pages;
		const menu::Layout& layout;
		int width, height;
		std::string out;

		// scrolled: how far its list or the credits are.
		void Draw(const std::string& name, float scrolled = 0) const
		{
			const CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
			const CGContextRef context = CGBitmapContextCreate(
				nullptr, size_t(width * kScale), size_t(height * kScale), 8, 0, space, kCGImageAlphaPremultipliedLast);
			CGContextTranslateCTM(context, 0, height * kScale);
			CGContextScaleCTM(context, layout.unit * kScale, -layout.unit * kScale);
			menu::Canvas canvas(context);
			canvas.Move(0, -layout.screen.top);
			const menu::Page page = pages.Current();
			pages.HasWholeScreen() ? parts.DrawClearBackground(canvas, layout.screen)
										 : parts.DrawBackground(canvas, layout.screen);
			if (pages.HasList()) // (drawn nowhere yet: the page tells of the first thing in it)
			{
				canvas.Save();
				canvas.ClipTo({});
				pages.DrawList(canvas);
				canvas.Restore();
			}
			pages.Draw(canvas);
			if (page == menu::Page::kHome)
			{
				parts.DrawPicture(
					canvas, "logo", layout.screen.MiddleX(), menu::HomePage::kLogoY, pages.home.LogoHeight());
			}
			if (page == menu::Page::kCredits)
			{
				DrawCredits(canvas, scrolled);
			}
			if (pages.HasList())
			{
				DrawList(canvas, scrolled);
			}
			if (pages.IsAsking())
			{
				canvas.Fill(layout.screen, 0xBA020822);
				pages.DrawAsked(canvas);
			}
			Save(context, out + name + ".png");
			CGContextRelease(context);
			CGColorSpaceRelease(space);
		}

		void DrawCredits(menu::Canvas& canvas, float position) const
		{
			const menu::Box area = pages.credits.Area();
			canvas.Save();
			canvas.Move(area.left, area.top - pages.credits.TopAt(position));
			pages.credits.DrawLines(canvas, 0, pages.credits.Count());
			canvas.Restore();
			parts.DrawScrollBar(canvas, layout.right - 12, 149, 1, position / pages.credits.End());
		}

		void DrawList(menu::Canvas& canvas, float scrolled) const
		{
			const menu::Box list = pages.ListArea();
			canvas.Save();
			canvas.ClipTo(list);
			canvas.Move(list.left, list.top - scrolled);
			pages.DrawList(canvas);
			canvas.Restore();
			const float end = pages.ListHeight() - list.Height();
			if (end > 0)
			{
				const menu::Box bar = pages.ListBar();
				parts.DrawScrollBar(canvas, bar.left, bar.top, (bar.Height() - 6) / 451, scrolled / end);
			}
		}
	};

	menu::Host MakeHost(const std::string& pictures, const std::string& credits, const std::string& gameFolder)
	{
		menu::Host host;
		host.mods = std::make_shared<mods::Mods>(gameFolder, gameFolder + "/own");
		host.version = "2.0";
		host.credits = ReadText(credits);
		host.pad = []
		{
			menu::Pad pad;
			pad.isThere = pad.canShake = true;
			pad.name = "Xbox Wireless Controller";
			pad.key = "Xbox One";
			pad.pressed = 1 << 12 | 1 << 20;
			return pad;
		};
		host.buttonPictures = [pictures](bool isWindows, std::function<void(const std::string&)> done)
		{
			done(pictures + (isWindows ? "/../buttons_windows" : "/../buttons_ios"));
		};
		host.files.isReady = host.files.hasPc = host.files.hasIos = true;
		host.files.hasSpeech = [](int) { return true; };
		return host;
	}

	// What GameBanana has at the moment.
	void DrawMods(const Drawing& drawing, mods::Mods& mods)
	{
		constexpr double kForPictures = 6;
		const auto wait = [](double seconds) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, seconds, false); };
		menu::Pages& pages = drawing.pages;
		pages.Show(menu::Page::kMods);
		drawing.Draw("mods_looking");
		while (mods.IsLooking())
		{
			wait(.1);
		}
		for (const float down : {0.f, 160.f})
		{
			const std::string name = down ? "mods_down" : "mods";
			drawing.Draw(name, down); // (it asks for the pictures)
			wait(kForPictures);
			drawing.Draw(name, down);
		}
		mods.SetSearch("miku");
		drawing.Draw("mods_search");
		if (pages.HasList())
		{
			const mods::ModPointer mod = mods.Shown()[0];
			pages.ShowMod(mod, 0);
			drawing.Draw("mod");
			wait(kForPictures);
			drawing.Draw("mod");
			pages.Press(false, 1, 0);
			drawing.Draw("mod_large");
			pages.GoBack();
			std::filesystem::create_directories(mods.library.FolderOf(*mod));
			mods.library.Add(mod);
			drawing.Draw("mod_on");
			pages.GoBack();
			mods.showsOwn = true;
			drawing.Draw("mods_own");
			mods.library.Delete(*mod);
		}
		mods.showsOwn = false;
		mods.SetSearch("");
	}

	// What the page with the files goes through when the player chooses them.
	void DrawChoosing(const Drawing& drawing, const std::string& name)
	{
		menu::Files& files = drawing.pages.GameFiles();
		menu::Status& status = drawing.pages.Now();
		const menu::Files before = files;
		status.looking = menu::Say("Looking at what you chose...");
		drawing.Draw(name + "_looking");
		status.looking.clear();
		status.problem = menu::Say("This is not the PC version or the iOS version of Sonic & All-Stars Racing Transformed.");
		drawing.Draw(name + "_wrong");
		files.isPcChosen = files.isIosChosen = files.canCopy = true;
		drawing.Draw(name + "_found_wrong");
		status.problem.clear();
		drawing.Draw(name + "_found");
		drawing.pages.Press(false, 0, 0);
		drawing.Draw(name + "_delete");
		drawing.pages.Close(drawing.pages.QuestionNumber());
		status.copying = "Data/GameAssets.M00   2310 of 7120 MB";
		status.copied = .32f;
		drawing.Draw(name + "_copying");
		status.copying.clear();
		files = before;
	}
} // namespace

// What the app has elsewhere.

void Log(const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	vprintf(format, arguments);
	va_end(arguments);
	printf("\n");
}

void files::UnpackMod(
	const std::string&, const ModPart&, const std::string&, const std::function<void(int64_t, int64_t)>&)
{
}

void files::WriteRacers(const std::string&, int)
{
}

int main(int count, char** words)
{
	if (count != 8)
	{
		return 2;
	}
	try
	{
		const std::string folder = words[1], out = words[2];
		const int width = atoi(words[3]), height = atoi(words[4]);
		const float taken = float(atof(words[6]));
		menu::Parts parts(folder);
		menu::Options options(out, {width * 3, height * 3, words[5], true, true, 120, "NL", "play.example.com"});
		const menu::Layout layout(float(width), float(height), taken, taken);
		const menu::Host host = MakeHost(folder, words[7], out + "game");
		menu::Pages pages(parts, options, layout, host, [](const char*) {});
		const Drawing drawing = {parts, pages, layout, width, height, out};
		{
			menu::Parts plain;
			menu::Pages plainPages(plain, options, layout, host, [](const char*) {});
			plainPages.GameFiles().isReady = plainPages.GameFiles().hasPc = plainPages.GameFiles().hasIos = false;
			const Drawing plainDrawing = {plain, plainPages, layout, width, height, out};
			plainDrawing.Draw("plain");
			DrawChoosing(plainDrawing, "plain");
		}
		pages.Now().hasUpdate = true;
		drawing.Draw("home");
		DrawMods(drawing, *host.mods);
		pages.Show(menu::Page::kTest);
		drawing.Draw("test_first");
		pages.Show(menu::Page::kSettings);
		drawing.Draw("settings");
		pages.Press(true, 0, 1); // a sharper picture than the level has
		pages.Press(true, 3, 0);
		drawing.Draw("changed", 90);
		pages.Press(false, menu::kLevels, 0); // the general settings
		drawing.Draw("general");
		for (int part = 1; part <= int(menu::GeneralPart::kOnline); ++part)
		{
			pages.Press(false, menu::kLevels + 1 + part, 0);
			drawing.Draw("general_" + std::to_string(part));
		}
		menu::Question typing = {menu::Say("FRIEND'S CODE"), "", {menu::Say("PLAY"), menu::Say("PASTE"), menu::Say("BACK")}, {}};
		typing.typed = [] { return "K7QPZ"; };
		pages.Ask(typing);
		drawing.Draw("typing");
		pages.Close(pages.QuestionNumber());
		pages.Show(menu::Page::kButtons);
		drawing.Draw("buttons");
		pages.Show(menu::Page::kPads);
		drawing.Draw("pads");
		pages.Show(menu::Page::kFiles);
		drawing.Draw("files");
		DrawChoosing(drawing, "files");
		pages.Show(menu::Page::kCredits);
		drawing.Draw("credits", 1200);
		pages.Ask({menu::Say("SAVE LOG"), menu::Say("The log is saved. Add that file to your report on GitHub."),
			{menu::Say("REPORT A PROBLEM"), menu::Say("OK")}, {}});
		drawing.Draw("question");
		pages.Close(pages.QuestionNumber());
		// (what the test finds on an iPhone 7 Plus, about)
		std::ofstream(options.TestResult()) << "verylow=6.1,12.2\nlow=9.4,12.9\nmedium=13.2,13.4\nhigh=19.8,13.6\n"
												 "steady=60,medium\nsteady=120,low\n";
		pages.Show(menu::Page::kTest);
		drawing.Draw("test");
		pages.Show(menu::Page::kSettings);
		drawing.Draw("settings_tested");
	}
	catch (const std::exception& error)
	{
		fprintf(stderr, "%s\n", error.what());
		return 1;
	}
	return 0;
}
