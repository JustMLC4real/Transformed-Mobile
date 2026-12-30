// How much two pictures of the picture test differ (guest/src/test/ParityTest.cpp), for dev/parity_ios.py.
//
// usage: picture_difference <first.bmp> <second.bmp> <like the first.bmp> <sheet.ppm>
// What differs between the first and the third, two runs with the same settings, moves by itself: those pixels and the ones
// around them are left out. The sheet has the first, the second and their difference four times as strong, half as large.
// (all three of 24 bits a pixel, and of one size)
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum
{
	kHeader = 54,
	kMovesFrom = 3, // of 255
	kSpread = 3,    // pixels around one that moves
	kStronger = 4,
	kLimits = 3
};

static const int kLimit[kLimits] = {2, 8, 32};

typedef struct
{
	int width, height, line;
	uint8_t* pixels; // the lowest row first, blue first
} Picture;

static Picture Read(const char* path)
{
	Picture picture = {0};
	uint8_t header[kHeader];
	FILE* const file = fopen(path, "rb");
	if (!file || fread(header, 1, kHeader, file) != kHeader)
	{
		fprintf(stderr, "no picture %s\n", path);
		exit(1);
	}
	picture.width = *(int32_t*)(header + 18);
	picture.height = *(int32_t*)(header + 22);
	picture.line = (picture.width * 3 + 3) & ~3;
	const size_t size = (size_t)picture.line * picture.height;
	picture.pixels = malloc(size);
	fseek(file, *(int32_t*)(header + 10), SEEK_SET);
	if (fread(picture.pixels, 1, size, file) != size)
	{
		fprintf(stderr, "%s ends too early\n", path);
		exit(1);
	}
	fclose(file);
	return picture;
}

// The largest difference of the three colours.
static int Difference(const Picture* a, const Picture* b, int x, int y)
{
	int most = 0;
	for (int colour = 0; colour < 3; ++colour)
	{
		const size_t at = (size_t)a->line * y + 3 * x + colour;
		const int difference = abs(a->pixels[at] - b->pixels[at]);
		most = difference > most ? difference : most;
	}
	return most;
}

static uint8_t* FindMoving(const Picture* a, const Picture* b)
{
	uint8_t* const moving = calloc(a->width, a->height);
	for (int y = 0; y < a->height; ++y)
	{
		for (int x = 0; x < a->width; ++x)
		{
			if (Difference(a, b, x, y) < kMovesFrom)
			{
				continue;
			}
			for (int down = -kSpread; down <= kSpread; ++down)
			{
				for (int across = -kSpread; across <= kSpread; ++across)
				{
					if (x + across >= 0 && x + across < a->width && y + down >= 0 && y + down < a->height)
					{
						moving[(size_t)(y + down) * a->width + x + across] = 1;
					}
				}
			}
		}
	}
	return moving;
}

static void WriteSheet(const char* path, const Picture* a, const Picture* b, const uint8_t* moving)
{
	FILE* const file = fopen(path, "wb");
	fprintf(file, "P6 %d %d 255\n", a->width / 2 * 3, a->height / 2);
	for (int y = a->height / 2 * 2 - 2; y >= 0; y -= 2)
	{
		for (int part = 0; part < 3; ++part)
		{
			for (int x = 0; x < a->width / 2 * 2; x += 2)
			{
				for (int colour = 2; colour >= 0; --colour)
				{
					const size_t at = (size_t)a->line * y + 3 * x + colour;
					const int first = a->pixels[at], second = b->pixels[at];
					const int apart = moving[(size_t)y * a->width + x] ? 0 : abs(first - second) * kStronger;
					const int value = part == 0 ? first : part == 1 ? second : apart;
					fputc(value > 255 ? 255 : value, file);
				}
			}
		}
	}
	fclose(file);
}

int main(int count, char** words)
{
	if (count != 5)
	{
		fputs("usage: picture_difference <first.bmp> <second.bmp> <like the first.bmp> <sheet.ppm>\n", stderr);
		return 2;
	}
	const Picture a = Read(words[1]), b = Read(words[2]), again = Read(words[3]);
	if (a.width != b.width || a.height != b.height || a.width != again.width || a.height != again.height)
	{
		fputs("they aren't of one size\n", stderr);
		return 1;
	}
	uint8_t* const moving = FindMoving(&a, &again);
	size_t compared = 0, over[kLimits] = {0};
	double sum = 0;
	int most = 0, mostX = 0, mostY = 0;
	for (int y = 0; y < a.height; ++y)
	{
		for (int x = 0; x < a.width; ++x)
		{
			if (moving[(size_t)y * a.width + x])
			{
				continue;
			}
			const int difference = Difference(&a, &b, x, y);
			++compared;
			sum += difference;
			for (int i = 0; i < kLimits; ++i)
			{
				over[i] += difference > kLimit[i];
			}
			if (difference > most)
			{
				most = difference;
				mostX = x;
				mostY = a.height - 1 - y;
			}
		}
	}
	const double all = compared ? compared : 1;
	for (int i = 0; i < kLimits; ++i)
	{
		printf(">%d: %.3f%%  ", kLimit[i], 100 * over[i] / all);
	}
	printf("mean %.2f  most %d at %d,%d  (%.1f%% of the picture compared)\n", sum / all, most, mostX, mostY,
		100.0 * compared / ((double)a.width * a.height));
	WriteSheet(words[4], &a, &b, moving);
	return 0;
}
