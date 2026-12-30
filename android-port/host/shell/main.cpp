// Runs the game from a shell, without the app. The picture goes to a window that nobody sees (picture_window.h), and can be
// saved to files.
//
//   sasrt <game folder> <image> [arguments for the game...]
//   sasrt chip <folder>      only the test of the graphics chip (chip/chip_test.cpp): result.txt in that folder
//
// Environment: SASRT_SIZE=1280x720 for the picture, SASRT_SHOTS=<seconds between saved pictures>, and those of
// test_input.cpp.
#include "chip/chip_test.h"
#include "run.h"
#include "picture_window.h"
#include "test_input.h"
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

std::atomic<int> g_framesShown;

namespace
{
	// A thread that tells in the log how many frames there are.
	void* ReportFrames(void*)
	{
		const int kSeconds = 5;
		for (int before = 0;;)
		{
			sleep(kSeconds);
			const int frames = g_framesShown;
			Log("frames: %d (%.1f a second)", frames, (frames - before) / double(kSeconds));
			HostD3DReport(frames - before);
			before = frames;
		}
	}

	// What the app answers in app/game_screen.cpp: here the game is always in front, and nobody presses the back key.

	int h_CameBack()
	{
		return 0;
	}

	int h_BackKey()
	{
		return 0;
	}

	int h_NoTest()
	{
		return 0;
	}

	const Export withoutApp[] = {
		{"h_CameBack", (void*)&h_CameBack},
		{"h_BackKey", (void*)&h_BackKey},
		{"h_TestAfterUpdate", (void*)&h_NoTest},
		{"h_TestHolds", (void*)&h_NoTest},
		{"h_TestNewLevel", (void*)&h_NoTest},
	};
	EXPORTS(withoutApp);
} // namespace

void HostFrameShown()
{
	++g_framesShown;
}

void HostFrameWait() {}

bool HostWantsSmallPicture()
{
	return false;
}

void HostSmallPicture(const std::vector<u32>&, float) {}

bool HostInFront()
{
	return true;
}

int main(int argc, char** argv)
{
	setenv("SASRT_SOUND", "null", 0); // (test runs are silent)
	Seconds();                        // the log counts from here
	if (argc == 3 && !strcmp(argv[1], "chip"))
	{
		g_gameFolder = argv[2];
		g_saveFolder = g_gameFolder + "/save"; // (DXVK keeps its files beside it)
		TestChip(g_gameFolder + "/result.txt");
		return 0;
	}
	if (argc < 3)
	{
		puts("sasrt <game folder> <image> [arguments]");
		return 2;
	}
	g_gameFolder = argv[1];
	if (const char* const size = getenv("SASRT_SIZE"))
	{
		sscanf(size, "%dx%d", &g_windowWidth, &g_windowHeight);
	}
	MakeWindow();
	pthread_t thread;
	pthread_create(&thread, nullptr, ReportFrames, nullptr);
	StartTestFingers();
	StartGame(argv[2], std::vector<std::string>(argv + 3, argv + argc));
	for (;;)
	{
		pause();
	}
}
