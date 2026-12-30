// Android's image reader: a window whose pictures go to the program.
#ifdef __ANDROID__
#include "picture_window.h"
#include "run.h"
#include <android/hardware_buffer.h>
#include <media/NdkImageReader.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>

namespace
{
	AImageReader* g_reader;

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

	// A thread that takes the frames from the reader, so that there is room for the next.
	void* TakePictures(void*)
	{
		const char* const shots = getenv("SASRT_SHOTS");
		const double secondsBetweenShots = shots ? atof(shots) : 0;
		double nextShot = secondsBetweenShots;
		int shotNumber = 0;
		for (;;)
		{
			usleep(4000);
			const double now = Seconds();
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
					Log("picture %s, frame %d", name, int(g_framesShown));
				}
			}
			AImage_delete(image);
		}
	}
} // namespace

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
	pthread_t thread;
	pthread_create(&thread, nullptr, TakePictures, nullptr);
}
#endif
