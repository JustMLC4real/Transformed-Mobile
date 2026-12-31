// Decodes a movie without the player: its pictures (YUV 4:2:0) and its sound (16 bits) go to files, for movie_test.py.
//
// usage: movie_test <usm> <pictures file> <sound file> <most pictures>
#include "../host/movie/adx.h"
#include "../host/movie/usm.h"
#include "../host/movie/video.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>

namespace
{
	struct File
	{
		const uint8_t* data = nullptr;
		size_t size = 0;
	};

	File Map(const char* path)
	{
		const int file = open(path, O_RDONLY);
		struct stat status;
		if (file < 0 || fstat(file, &status))
		{
			return {};
		}
		void* const mapped = mmap(nullptr, status.st_size, PROT_READ, MAP_SHARED, file, 0);
		return mapped == MAP_FAILED ? File{} : File{(const uint8_t*)mapped, size_t(status.st_size)};
	}

	void WritePlane(FILE* out, const std::vector<uint8_t>& plane, int stride, int width, int height)
	{
		for (int y = 0; y < height; ++y)
		{
			fwrite(&plane[y * stride], width, 1, out);
		}
	}

	void Write(FILE* out, const movie::Picture& picture)
	{
		WritePlane(out, picture.y, picture.stride, picture.width, picture.height);
		WritePlane(out, picture.u, picture.stride / 2, picture.width / 2, picture.height / 2);
		WritePlane(out, picture.v, picture.stride / 2, picture.width / 2, picture.height / 2);
	}

	void DecodePictures(const File& usm, FILE* out, int most)
	{
		typedef std::chrono::steady_clock Clock;
		movie::VideoDecoder decoder;
		movie::UsmStream stream(usm.data, usm.size, movie::UsmStream::kPictures);
		movie::UsmStream::Piece piece;
		Clock::duration spent{};
		int count = 0;
		while (count < most && stream.Next(piece))
		{
			const Clock::time_point start = Clock::now();
			const movie::Picture* const picture = decoder.Decode(piece.data, piece.size);
			spent += Clock::now() - start;
			if (picture)
			{
				Write(out, *picture);
				++count;
			}
		}
		if (count < most && decoder.Last())
		{
			Write(out, *decoder.Last());
			++count;
		}
		const double each = std::chrono::duration<double, std::milli>(spent).count() / std::max(1, count);
		printf("%d pictures of %dx%d, %.2f ms each\n", count, decoder.Width(), decoder.Height(), each);
	}

	void DecodeSound(const File& usm, FILE* out)
	{
		movie::AdxDecoder decoder;
		movie::UsmStream stream(usm.data, usm.size, movie::UsmStream::kSound);
		movie::UsmStream::Piece piece;
		std::deque<float> samples;
		while (stream.Next(piece))
		{
			decoder.Add(piece.data, piece.size, samples);
		}
		for (const float sample : samples)
		{
			const int16_t whole = int16_t(lrintf(sample * 32768));
			fwrite(&whole, sizeof(whole), 1, out);
		}
		printf("sound: %d channels of %d Hz, %zu samples each; there should be %u\n", decoder.Channels(),
			decoder.Rate(), samples.size() / 2, decoder.SampleCount());
	}
} // namespace

int main(int count, char** arguments)
{
	if (count != 5)
	{
		return 2;
	}
	const File usm = Map(arguments[1]);
	FILE* const pictures = fopen(arguments[2], "wb");
	FILE* const sound = fopen(arguments[3], "wb");
	if (!usm.data || !pictures || !sound)
	{
		printf("a file can't be opened\n");
		return 1;
	}
	DecodePictures(usm, pictures, atoi(arguments[4]));
	DecodeSound(usm, sound);
	fclose(pictures);
	fclose(sound);
	return 0;
}
