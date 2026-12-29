// Runs the game from a shell, without the app. The picture goes to an image reader, and can be saved to files.
//
//   sasrt <game folder> <image> [arguments for the game...]
//   sasrt chip <folder>      only the test of the graphics chip (chip/chip_test.cpp): result.txt in that folder
//
// Environment: SASRT_SIZE=1280x720 for the picture, SASRT_SHOTS=<seconds between saved pictures>, and those of
// test_input.cpp.
#include "chip/chip_test.h"
#include "run.h"
#include "test_input.h"
#include <android/hardware_buffer.h>
#include <atomic>
#include <media/NdkImageReader.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

namespace
{
	AImageReader* g_reader;
	std::atomic<int> g_frames;

	// In the simplest kind of picture file: a line of text, and three bytes a pixel.
	bool SavePicture(AImage* image, const std::string& path)
	{
		const int kBytesInImage = 4, kBytesInFile = 3;
		u8* pixels = nullptr;
		int size = 0;
		i32 rowSize = 0, width = 0, height = 0;
		AImage_getPlaneData(image, 0, &pixels, &size);
		AImage_getPlaneRowStride(image, 0, &rowSize);
		AImage_getWidth(image, &width);
		AImage_getHeight(image, &height);
		FILE* const file = pixels ? fopen(path.c_str(), "wb") : nullptr;
		if (!file)
		{
			return false;
		}
		fprintf(file, "P6 %d %d 255\n", width, height);
		std::string row(size_t(width) * kBytesInFile, 0);
		for (int y = 0; y < height; ++y)
		{
			const u8* const from = pixels + size_t(rowSize) * y;
			for (int x = 0; x < width; ++x)
			{
				memcpy(&row[size_t(x) * kBytesInFile], from + x * kBytesInImage, kBytesInFile);
			}
			fwrite(row.data(), 1, row.size(), file);
		}
		fclose(file);
		return true;
	}

	// A thread that takes the frames from the reader, so that there is room for the next, and tells in the log how many
	// there are.
	void* TakePictures(void*)
	{
		const double kSecondsBetweenReports = 5;
		const char* const shots = getenv("SASRT_SHOTS");
		const double secondsBetweenShots = shots ? atof(shots) : 0;
		double nextShot = secondsBetweenShots, nextReport = kSecondsBetweenReports;
		int shotNumber = 0, framesBefore = 0;
		for (;;)
		{
			usleep(4000);
			const double now = Seconds();
			if (now >= nextReport)
			{
				const int frames = g_frames;
				Log("frames: %d (%.1f a second)", frames, (frames - framesBefore) / kSecondsBetweenReports);
				HostD3DReport(frames - framesBefore);
				framesBefore = frames;
				nextReport += kSecondsBetweenReports;
			}
			AImage* image = nullptr;
			if (AImageReader_acquireLatestImage(g_reader, &image) != AMEDIA_OK || !image)
			{
				continue;
			}
			if (secondsBetweenShots > 0 && now >= nextShot)
			{
				nextShot = now + secondsBetweenShots;
				char name[64];
				snprintf(name, sizeof name, "/shot_%03d.ppm", shotNumber++);
				if (SavePicture(image, g_saveFolder + name))
				{
					Log("picture %s, frame %d", name, int(g_frames));
				}
			}
			AImage_delete(image);
		}
	}

	void MakeWindow()
	{
		const uint64_t kUse = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN;
		const int kMostImages = 8;
		if (AImageReader_newWithUsage(
				g_windowWidth, g_windowHeight, AIMAGE_FORMAT_RGBA_8888, kUse, kMostImages, &g_reader) ||
			AImageReader_getWindow(g_reader, &g_window))
		{
			Fatal("no picture surface");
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
		{"_h_CameBack", (void*)&h_CameBack},
		{"_h_BackKey", (void*)&h_BackKey},
		{"_h_TestAfterUpdate", (void*)&h_NoTest},
		{"_h_TestHolds", (void*)&h_NoTest},
		{"_h_TestNewLevel", (void*)&h_NoTest},
	};
	EXPORTS(withoutApp);
} // namespace

void HostFrameShown()
{
	++g_frames;
}

void HostFrameWait() {}

bool HostWantsSmallPicture()
{
	return false;
}

void HostSmallPicture(const std::vector<u32>&, float) {}

void* HostVulkan()
{
	return nullptr;
}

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
	pthread_create(&thread, nullptr, TakePictures, nullptr);
	StartTestFingers();
	StartGame(argv[2], std::vector<std::string>(argv + 3, argv + argc));
	for (;;)
	{
		pause();
	}
}
