#include "files/made_art.h"
#include "art/art.h"
#include "files/disk.h"
#include "files/ios_version.h"
#include "guest.h"
#include <exception>
#include <functional>
#include <sys/stat.h>
#include <unistd.h>

using files::IsThere;

namespace
{
	constexpr int kVersion = 7; // (as Art.java has it; it goes up when they are made in another way)
	constexpr int64_t kEnoughSpace = 100 << 20; // with less than this left on the device, that may be why making something fails
	const char* const kMenuMade = "/menu_made.";
	const char* const kTouchMade = "/touch_made.";
	const char* const kTouchLacks = "/touch_lacks.";
	const char* const kTouchFiles[] = {"/touch_ios.tex", "/hud_ios.bin", "/intro_ios.bin", "/pause_ios.bin"};

	std::string MarkOf(const std::string& files, const char* what, int version = kVersion)
	{
		return files + what + std::to_string(version);
	}

	void SetMark(const std::string& files, const char* what)
	{
		for (int older = 1; older < kVersion; ++older)
		{
			unlink(MarkOf(files, what, older).c_str());
		}
		art::SaveFile(MarkOf(files, what), {});
	}

	// Makes pictures in a folder the first time; nothing when that doesn't work. lastMade: one of them.
	std::string MadeOnce(const std::string& folder, const char* lastMade, const std::function<void()>& make)
	{
		if (IsThere(folder + "/" + lastMade))
		{
			return folder;
		}
		try
		{
			mkdir(folder.c_str(), 0770);
			make();
			return folder;
		}
		catch (const std::exception& error)
		{
			Log("no pictures of buttons: %s", error.what());
			return "";
		}
	}
} // namespace

std::string MenuPictures(const std::string& files)
{
	return files + "/menu";
}

bool HasMenuPictures(const std::string& files)
{
	return IsThere(MarkOf(files, kMenuMade));
}

void MakeMenuPictures(const std::string& data, const std::string& files)
{
	mkdir(MenuPictures(files).c_str(), 0770);
	art::MakeStartScreen(data, MenuPictures(files));
	SetMark(files, kMenuMade);
}

std::string ButtonPictures(const std::string& data, const std::string& files, bool isWindows)
{
	const std::string folder = files + (isWindows ? "/buttons_windows" : "/buttons_ios");
	return MadeOnce(folder, "wheel.png",
		[&]
		{
			isWindows ? art::MakeWindowsButtonPictures(data, folder)
					  : art::MakeIosButtonPictures(files::IosFolder(files), folder);
		});
}

std::string TestButtonPictures(const std::string& files)
{
	const std::string folder = files + "/buttons_test";
	return HasTouchScreens(files)
			   ? MadeOnce(folder, "quit_red.png", [&] { art::MakeTestButtons(files::IosFolder(files), folder); })
			   : "";
}

bool HasTouchScreens(const std::string& files)
{
	return IsThere(MarkOf(files, kTouchMade));
}

bool LacksTouchScreens(const std::string& files)
{
	return IsThere(MarkOf(files, kTouchLacks));
}

void MakeTouchScreens(const std::string& data, const std::string& files)
{
	try
	{
		art::MakeTouchScreens(data, files::IosFolder(files), files);
		SetMark(files, kTouchMade);
	}
	catch (const std::exception& error)
	{
		if (files::FreeSpace(files) < kEnoughSpace)
		{
			throw;
		}
		Log("no touch screens of this iOS version: %s", error.what());
		for (const char* const file : kTouchFiles)
		{
			unlink((files + file).c_str());
		}
		SetMark(files, kTouchLacks);
	}
}

void ForgetTouchScreens(const std::string& files)
{
	unlink(MarkOf(files, kTouchMade).c_str());
	unlink(MarkOf(files, kTouchLacks).c_str());
}
