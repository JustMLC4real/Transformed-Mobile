// Loads the game's library, build/game.so, and runs it. guest/include/GameImage.h tells what the two sides give each
// other.
#include "loader.h"
#include "../guest/include/GameImage.h"
#include <cstdlib>
#include <dlfcn.h>
#include <map>
#include <mutex>

const void* g_constructor;

namespace
{
	const GameImage* g_image;

	// What the game calls instead of a function the host doesn't have. (A result with a fraction is left undefined.)
	u64 Missing()
	{
		static std::mutex lock;
		static std::map<std::string, int> calls;
		char caller[600];
		FunctionName(__builtin_return_address(0), caller, sizeof caller);
		std::lock_guard<std::mutex> hold(lock);
		if (calls[caller]++ == 0)
		{
			Log("NOT AVAILABLE: a function that %s calls (returns 0); see \"missing\" above", caller);
		}
		return 0;
	}

	// Gives how many the game asks for.
	int GiveFunctions()
	{
		std::string missing;
		int count = 0;
		for (; g_image->names[count]; ++count)
		{
			void* const function = HostFunction(g_image->names[count]);
			g_image->places[count] = function ? function : reinterpret_cast<void*>(&Missing);
			if (!function)
			{
				missing += std::string(" ") + g_image->names[count];
			}
		}
		if (!missing.empty())
		{
			Log("missing:%s", missing.c_str());
		}
		return count;
	}
} // namespace

void LoadGame(const char* imagePath, const char* mapPath)
{
	void* const library = dlopen(imagePath, RTLD_NOW | RTLD_LOCAL);
	if (!library)
	{
		Fatal("the game's library can't be loaded: %s", dlerror());
	}
	g_image = static_cast<const GameImage*>(dlsym(library, "g_game"));
	if (!g_image)
	{
		Fatal("%s is not the game's library", imagePath);
	}
	const size_t names = ReadFunctionNames(g_image, mapPath);
	const int functions = GiveFunctions();
	FillGameKeys(*g_image);
	Log("the game's library is loaded: %d functions of the host, %zu names", functions, names);
}

void RunGameConstructors()
{
	for (auto constructor = g_image->firstConstructor; constructor != g_image->lastConstructor; ++constructor)
	{
		g_constructor = reinterpret_cast<const void*>(*constructor);
		(*constructor)();
	}
	g_constructor = nullptr;
}

const void* AddressInGame()
{
	return g_image;
}

int RunGameMain()
{
	static char s_commandLine[] = "";
	const int kShow = 5;
	return g_image->main(s_commandLine, kShow);
}
