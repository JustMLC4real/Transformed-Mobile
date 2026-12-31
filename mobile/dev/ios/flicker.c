// Looks for flicker in the frames that the game kept with SASRT_BURST (ios/justmtl/burst.h): places that are different in one
// frame, while the frames before and after it are alike.
//
// cc -O2 -o flicker dev/ios/flicker.c && ./flicker burst.raw [width height]
// ./flicker burst.raw <width> <height> <frame> <out.bmp> writes one of the frames.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	kTile = 10,
	kBytes = 4,
	kLeast = 14, // of 255: less is only a bit of moving
};

static double Difference(const unsigned char* a, const unsigned char* b, int width, int x, int y)
{
	int sum = 0;
	for (int row = y; row < y + kTile; ++row)
	{
		for (int byte = x * kBytes; byte < (x + kTile) * kBytes; ++byte)
		{
			const int at = row * width * kBytes + byte;
			sum += byte % kBytes == 3 ? 0 : abs(a[at] - b[at]);
		}
	}
	return sum / (double)(kTile * kTile * 3);
}

static int WriteBmp(const char* path, const unsigned char* pixels, int width, int height)
{
	FILE* const file = fopen(path, "wb");
	if (!file)
	{
		return 1;
	}
	const int size = width * height * kBytes;
	const int numbers[] = {54 + size, 0, 54, 40, width, -height, 1 | 32 << 16, 0, size, 0, 0, 0, 0};
	fwrite("BM", 1, 2, file);
	fwrite(numbers, sizeof(numbers), 1, file);
	fwrite(pixels, 1, size, file);
	return fclose(file);
}

int main(int count, char** arguments)
{
	const int width = count > 3 ? atoi(arguments[2]) : 480, height = count > 3 ? atoi(arguments[3]) : 270;
	const size_t size = (size_t)width * height * kBytes;
	FILE* const file = count > 1 ? fopen(arguments[1], "rb") : NULL;
	unsigned char* frames[3] = {malloc(size), malloc(size), malloc(size)};
	if (!file)
	{
		fprintf(stderr, "usage: flicker <burst.raw> [width height [frame out.bmp]]\n");
		return 1;
	}
	if (count > 5)
	{
		fseek(file, atoi(arguments[4]) * (long)size, SEEK_SET);
		return fread(frames[0], 1, size, file) != size || WriteBmp(arguments[5], frames[0], width, height);
	}
	int number = 0, bad = 0;
	for (; fread(frames[2], 1, size, file) == size; ++number)
	{
		int tiles = 0, atX = 0, atY = 0;
		double worst = 0;
		for (int y = 0; number > 1 && y + kTile <= height; y += kTile)
		{
			for (int x = 0; x + kTile <= width; x += kTile)
			{
				const double before = Difference(frames[0], frames[1], width, x, y);
				const double after = Difference(frames[1], frames[2], width, x, y);
				const double least = before < after ? before : after;
				if (least > kLeast && Difference(frames[0], frames[2], width, x, y) < least / 3)
				{
					++tiles;
					if (least > worst)
					{
						worst = least;
						atX = x;
						atY = y;
					}
				}
			}
		}
		if (tiles)
		{
			++bad;
			printf("frame %4d: %4d places, the worst at %d,%d: %.0f\n", number - 1, tiles, atX, atY, worst);
		}
		unsigned char* const first = frames[0];
		frames[0] = frames[1];
		frames[1] = frames[2];
		frames[2] = first;
	}
	printf("%d of %d frames have places that flicker\n", bad, number);
	return 0;
}
