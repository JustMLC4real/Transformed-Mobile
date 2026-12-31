// What every file of the host side builds on.
//
// The game is a library of its own, build/game.so, compiled from Re-Transformed's source as any other Android code: 64
// bits, with Android's C library. Only what it asks of Windows, and a few things of the port itself, are missing in it.
// Those are here, in the host.
//
// From the game to the host. Each file here has a table of the functions that it offers, by the name that the game
// calls them by (Export, EXPORTS); the loader gives the game their addresses (image/). The names of those functions
// here have a letter for where they come from: K_ kernel32 and the like, U_ user32, C_ the C library, h_ the port's
// own. They have to take and give exactly what the game's own headers say (guest/include). Of those types, mind these:
//   - DWORD, LONG, UINT and BOOL are numbers of 32 bits, as on Windows, also where Android's long would have 64.
//   - a handle (HANDLE, HWND, HMODULE...) is as wide as a pointer, as WPARAM, LPARAM, SIZE_T and DWORD_PTR are.
//   - a wchar_t has 16 bits in the game: here that is a u16.
//
// From the host to the game: a function that the game gives, such as the start of a thread or its window procedure, is
// called as it is.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t i32;
typedef int64_t i64;
typedef u64 Handle; // a handle of Windows, which is only a number here

// ---- run.cpp

void Log(const char* format, ...) __attribute__((format(printf, 1, 2)));
[[noreturn]] void Fatal(const char* format, ...) __attribute__((format(printf, 1, 2)));

extern std::string g_gameFolder, g_saveFolder, g_commandLine;

// ---- image/imports.cpp: the functions the game can call

struct Export
{
	const char* name;
	void* address;
};

// Makes a file's functions known to the loader.
struct ExportList
{
	ExportList(const Export* list, size_t count);
};

#define EXPORTS(list) static const ExportList s_exports_##list(list, sizeof(list) / sizeof(list[0]))

void* HostFunction(const char* name); // nullptr when the host has no such function

// ---- image/function_names.cpp

// Which function of the game, or else of which library, an address is in, for the log.
const char* FunctionName(const void* address, char* out, size_t size);

// ---- windows/host_path.cpp

// A path the game uses, as a file here, in whatever upper and lower case it is there.
std::string HostPath(const char* windowsPath, bool create);

// ---- windows/user.cpp: the window

struct ANativeWindow; // (on iOS what is behind the pointer is a CAMetalLayer)
extern ANativeWindow* g_window;
extern int g_windowWidth, g_windowHeight;
const Handle kWindowHandle = 0x10010; // the one window, as the game knows it

void HostPostMessage(u32 message, u64 wParam, i64 lParam);
