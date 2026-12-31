// The game's library as the host sees it (GameImage.h).
#include <windows.h>
#include "GameImage.h"

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previousInstance, LPSTR commandLine, int show);

extern "C"
{
	// (made by scripts/android/link_guest.py)
	extern const char* const g_importNames[];
	extern void* g_importPlaces[];

	// (guest/constructors.ld)
	extern GameImage::Constructor* const g_firstConstructor[];
	extern GameImage::Constructor* const g_lastConstructor[];
}

static int Main(char* commandLine, int show)
{
	return WinMain(GetModuleHandleA(0), 0, commandLine, show);
}

extern "C" __attribute__((visibility("default"))) const GameImage g_game;
constexpr GameImage g_game = {g_importNames, g_importPlaces, g_firstConstructor, g_lastConstructor, Main};
