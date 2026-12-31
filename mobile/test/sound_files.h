// What decoder_test.cpp and engine_test.cpp share: the code books that they need, and the .wav files that they write.
#pragma once
#include "../host/sound/codebooks_file.h"
#include "../host/sound/library.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

// file: the game's program, or books.bin.
inline void UseCodebooksOf(const char* file, sound::Library& library)
{
	static std::vector<uint8_t> s_books;
	s_books = sound::ReadCodebooks({file});
	if (s_books.empty())
	{
		printf("no code books in %s\n", file);
		exit(1);
	}
	library.codebooks.Use(s_books.data());
}

inline void WriteWave(const char* path, const std::vector<int16_t>& samples, uint32_t channels, uint32_t rate)
{
	struct Header
	{
		char riff[4] = {'R', 'I', 'F', 'F'};
		uint32_t riffSize;
		char wave[8] = {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
		uint32_t formatSize = 16;
		uint16_t format = 1, channels; // 1: whole numbers
		uint32_t rate, bytesPerSecond;
		uint16_t bytesPerFrame, bits = 16;
		char data[4] = {'d', 'a', 't', 'a'};
		uint32_t dataSize;
	};

	Header header;
	header.dataSize = uint32_t(samples.size() * 2);
	header.riffSize = header.dataSize + 36;
	header.channels = uint16_t(channels);
	header.rate = rate;
	header.bytesPerFrame = uint16_t(2 * channels);
	header.bytesPerSecond = rate * header.bytesPerFrame;
	FILE* const file = fopen(path, "wb");
	if (!file)
	{
		printf("%s can't be written\n", path);
		exit(1);
	}
	fwrite(&header, sizeof(header), 1, file);
	fwrite(samples.data(), 2, samples.size(), file);
	fclose(file);
}
