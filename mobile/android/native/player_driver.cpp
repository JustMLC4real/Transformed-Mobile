// A graphics driver that the player chose, such as Turnip, instead of the device's own (PlayerDriver.java has unpacked
// it). libadrenotools gives a second copy of Android's Vulkan library that takes its driver from the player's folder.
//
// Such a driver can stop the game at any moment until the first pictures are there, and hang too. So a file is there
// from just before it is opened until enough pictures were shown: when the app finds it afterwards, it goes back to the
// device's own.
#include "player_driver.h"
#include "run.h"
#include <adrenotools/driver.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <fstream>
#include <stdlib.h>
#include <string>
#include <unistd.h>

namespace
{
	const char* const kLibrary =
		"player_driver.so";        // whatever it was called: the device's own may be loaded by that name
	const u32 kFramesOfProof = 60; // some phones hang only in the first shadow map, and not at the first picture

	std::string g_mark; // the file that tells that a driver is on trial, or empty

	void PutMark(const std::string& path)
	{
		const int file = open(path.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0600);
		if (file >= 0)
		{
			fsync(file);
			close(file);
			g_mark = path;
		}
	}

	// libadrenotools quietly takes the device's own when the player's can't be loaded.
	bool IsInUse()
	{
		std::ifstream maps("/proc/self/maps");
		std::string line;
		while (std::getline(maps, line))
		{
			if (line.find(kLibrary) != std::string::npos)
			{
				return true;
			}
		}
		return false;
	}
} // namespace

void* HostVulkan()
{
	const char* const given = getenv("SASRT_DRIVER");
	if (!given)
	{
		return nullptr;
	}
	const std::string folder = std::string(given) + "/";
	if (!getenv("SASRT_CHIPTEST")) // (its pictures don't come on the screen)
	{
		PutMark(std::string(given) + "_trying");
	}
	// Turnip up to Mesa 26.2 says Vulkan 1.0 on the smaller Adreno 6xx chips, which lack one thing that the game
	// doesn't use; with this it says what it can do. Others don't know the word.
	setenv("TU_DEBUG", "noconform", 0);
	void* const library = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, nullptr,
		(folder + "hooks").c_str(), folder.c_str(), kLibrary, nullptr, nullptr);
	void* const find = library ? dlsym(library, "vkGetInstanceProcAddr") : nullptr;
	if (find)
	{
		Log("the player's own graphics driver: %s", given);
	}
	else
	{
		// (the mark stays, so that the player hears of it)
		const char* const why = dlerror();
		Log("THE PLAYER'S OWN GRAPHICS DRIVER DOES NOT OPEN (%s): the device's own is used",
			why ? why : "no reason given");
	}
	return find;
}

void PlayerDriverFrame()
{
	// (counted by the ones that reached the screen: a driver may draw them all and not get the window)
	if (g_mark.empty() || !g_framesOnScreen || g_framesOnScreen() < kFramesOfProof)
	{
		return;
	}
	if (IsInUse())
	{
		Log("the player's own graphics driver works");
		unlink(g_mark.c_str());
	}
	else
	{
		Log("THE PLAYER'S OWN GRAPHICS DRIVER WAS NOT TAKEN: the device's own is used");
	}
	g_mark.clear();
}
