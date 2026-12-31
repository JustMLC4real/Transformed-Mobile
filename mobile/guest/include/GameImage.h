// How the game's library (build/game.so) and the host find each other: the one thing that the library shows is a
// GameImage with the name g_game. Both sides include this file.
//
// What the game asks of Windows and of the port is not in the library. For each such function scripts/android/link_guest.py
// puts a small one in it that goes on to the place in `places`, where the host has put its own function
// (host/image/loader.cpp). The C library's functions the game has from Android itself.
#pragma once

struct GameImage
{
	// the functions that the host has to give: their names, with nullptr after the last, and where each goes
	const char* const* names;
	void** places;

	// what C++ does before the program starts. The system would do it while it loads the library, which is before the
	// host's functions are there: so the host calls these itself.
	typedef void Constructor();
	Constructor* const* firstConstructor;
	Constructor* const* lastConstructor; // one past it

	int (*main)(char* commandLine, int show); // WinMain

	// the keys of the game's files, empty: the host fills them (host/image/program_keys.cpp)
	unsigned char* packKey;     // 1024 bytes, of the lists of the packs (.toc)
	unsigned char* databaseKey; // 16 bytes, of the .zat and .zml files
};
