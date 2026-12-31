// Loading the game's library and starting its code. The work is divided over loader.cpp (the library, and running it),
// imports.cpp (the functions of the host that it calls), program_keys.cpp and function_names.cpp.
#pragma once
#include "guest.h"

void LoadGame(const char* imagePath, const char* mapPath); // the map is optional: names in the crash report

// Both on the game's main thread.
void RunGameConstructors();
int RunGameMain();

const void* AddressInGame(); // of something in the game's library

extern const void* g_constructor; // the one that runs now, or nullptr: for the crash report

// ---- program_keys.cpp

struct GameImage;
void FillGameKeys(const GameImage& image); // out of the PC version's program in the game's folder

// ---- function_names.cpp

// address: of anything in the game's library. Gives how many names there are.
size_t ReadFunctionNames(const void* address, const char* mapPath);
