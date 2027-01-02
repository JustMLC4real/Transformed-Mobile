// What the shell program (shell/main.cpp) and the app (app/game_screen.cpp) share: starting the game, and telling it
// what the player does.
#pragma once
#include "guest.h"
#include <functional>
#include <vector>

// ---- run.cpp

extern int g_logFile;    // where the log goes: 1, or the app's file
extern int g_gameThread; // the game's main thread, by the system's number

double Seconds(); // since the start

// g_gameFolder is set; the environment has SASRT_SAVE when the saved game is to be elsewhere than in it.
// loaded: its library is in the memory, and nothing of it ran yet. That is only the first time.
// ended: the game has ended, and it can be started anew. Without it the program ends with the game.
void StartGame(const char* imagePath, const std::vector<std::string>& arguments,
	const std::function<void()>& loaded = nullptr, std::function<void()> ended = nullptr);

// The game ends its program: on its main thread, and it doesn't come back.
[[noreturn]] void EndGame(int code);

// ---- crash_report.cpp

void ReportCrashes();         // from here on, for every thread
void UseOwnStackForCrashes(); // for the thread that calls it, so that also a full stack is reported

// ---- windows/input.cpp

void HostKey(int scanCode, bool isDown); // the PC's scan code, DirectInput's number of the key

// The fingers of one change, at most 10. For each: its number, x and y in pixels of the window, and Windows' flags (1
// it moves, 2 goes down, 4 goes up, 8 it touches).
void HostTouch(const int* idXYFlags, int count);

// buttons: XInput's, or below 0 when the pad has gone. The two triggers go from 0 to 1; the sticks, left x and y and
// right x and y, from -1 to 1.
void HostPad(int number, int buttons, const float* triggersAndSticks);

// Which of its buttons does what in a race: for each PadButtons::Action a button (windows/pad_buttons.h).
void HostPadButtons(int number, const int* buttons);

// How strong the heavy and the light motor of a pad go from now on, 0 to 1.
void HostShake(int number, float heavy, float light, float top);

// Waits until a pad is to shake in another way: its number, and each motor in 8 bits (the heavy one first).
int HostNextShake();

// ---- the graphics

void HostD3DReport(int frames);   // what the calls took since the last time, in the log
extern u64 (*g_gpuIdleTime)();    // how long the video chip had nothing to do so far, in microseconds; or 0
extern u32 (*g_framesOnScreen)(); // how many frames the device took to show so far; or 0
extern u32 (*g_measurePasses)(
	u32 frames); // how long each step of drawing takes, to the log; or 0. (0): is it still on?
extern void (*g_showEvery)(u32 milliseconds); // shows a frame only so long after the last one, or 0. (0): shows all
extern void (*g_showEachFrame)(bool isWanted); // none is left out for a later one; 0 where that never happens

// ---- app/game_screen.cpp or shell/main.cpp: what the graphics and the sound ask of either

void HostFrameWait();  // before a frame is shown, on the game's drawing thread: stays there while the app is away
void HostFrameShown(); // after it
bool HostInFront();    // whether the app is on the screen
void* HostVulkan();    // vkGetInstanceProcAddr of a driver that the player chose, or nullptr: the device's own

// A small copy of a frame that is about to be shown: whether it is wanted, and a few frames later its pixels, with the
// shape of the frame itself (its width by its height).
const int kSmallWidth = 256, kSmallHeight = 144;
bool HostWantsSmallPicture();
void HostSmallPicture(const std::vector<u32>& pixels, float shape);
