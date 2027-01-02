// The thread that decodes stays a second of sound and six pictures ahead; the pictures are taken by the thread that
// draws, and the sound by the one that mixes it. It also makes the colours: that took the thread that draws up to 20 ms
// of a picture's 33, so the movie skipped.
#include "movie.h"
#include "adx.h"
#include "threads.h"
#include "usm.h"
#include "video.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace movie
{
	namespace
	{
		const size_t kPicturesAhead = 6, kPicturesToStart = 3;
		const size_t kSecondOfSound = 2 * 48000; // samples, of both sides

		// A row of shades from 16 to 235 (BT.601, as the movies have them) to colours from 0 to 255; the factors in
		// 65536ths. u and v have a value for each pixel here, so that the compiler does sixteen pixels at once.
		void RowToBgra(const uint8_t* luma, const uint8_t* u, const uint8_t* v, int width, uint8_t* to)
		{
			const auto shade = [](int value)
			{
				return uint8_t(std::clamp(value >> 16, 0, 255));
			};
			for (int x = 0; x < width; ++x)
			{
				const int light = (luma[x] - 16) * 76309 + 32768, blue = u[x] - 128, red = v[x] - 128;
				to[x * 4] = shade(light + 132201 * blue);
				to[x * 4 + 1] = shade(light - 25675 * blue - 53279 * red);
				to[x * 4 + 2] = shade(light + 104597 * red);
				to[x * 4 + 3] = 255;
			}
		}

		std::vector<uint8_t> ToBgra(const Picture& picture)
		{
			std::vector<uint8_t> bgra(size_t(picture.width) * picture.height * 4);
			std::vector<uint8_t> u(picture.width + 1), v(picture.width + 1);
			for (int y = 0; y < picture.height; ++y)
			{
				if (y % 2 == 0) // (two rows have the same)
				{
					const int row = (y / 2) * (picture.stride / 2);
					for (int x = 0; x < (picture.width + 1) / 2; ++x)
					{
						u[x * 2] = u[x * 2 + 1] = picture.u[row + x];
						v[x * 2] = v[x * 2 + 1] = picture.v[row + x];
					}
				}
				RowToBgra(&picture.y[y * picture.stride], u.data(), v.data(), picture.width, &bgra[size_t(y) * picture.width * 4]);
			}
			return bgra;
		}
	} // namespace

	struct Movie::Shown
	{
		int number;
		int width, height;
		std::vector<uint8_t> bgra;
	};

	Movie::Movie() = default;

	Movie::~Movie()
	{
		m_stop = true;
		m_room.notify_all();
		if (m_thread.joinable())
		{
			m_thread.join();
		}
		if (m_file)
		{
			munmap((void*)m_file, m_size);
		}
	}

	bool Movie::Open(const char* path, bool loop)
	{
		const int file = open(path, O_RDONLY);
		if (file < 0)
		{
			return false;
		}
		struct stat status;
		fstat(file, &status);
		m_size = status.st_size;
		void* const mapped = mmap(nullptr, m_size, PROT_READ, MAP_SHARED, file, 0);
		close(file);
		if (mapped == MAP_FAILED)
		{
			return false;
		}
		m_file = (const uint8_t*)mapped;
		madvise(mapped, m_size, MADV_SEQUENTIAL);
		if (!IsUsm(m_file, m_size))
		{
			return false;
		}
		m_loop = loop;
		m_thread = std::thread([this] { Run(); });
		return true;
	}

	// ---- for whoever shows and plays it

	bool Movie::Due(double when)
	{
		std::lock_guard<std::mutex> hold(m_pictureLock);
		return !m_pictures.empty() && m_pictures.front()->number / m_rate <= when;
	}

	bool Movie::Take(double when, double tooLate, uint8_t* to, int pitch)
	{
		std::unique_ptr<Shown> next;
		{
			std::lock_guard<std::mutex> hold(m_pictureLock);
			while (!m_pictures.empty() && m_pictures.front()->number / m_rate <= (next ? tooLate : when))
			{
				next = std::move(m_pictures.front());
				m_pictures.pop_front();
			}
		}
		if (!next)
		{
			return false;
		}
		m_room.notify_all();
		m_lastTaken = next->number;
		if (to)
		{
			for (int y = 0; y < next->height; ++y)
			{
				memcpy(to + y * pitch, &next->bgra[size_t(y) * next->width * 4], next->width * 4);
			}
		}
		return true;
	}

	bool Movie::Over(double when)
	{
		std::lock_guard<std::mutex> hold(m_pictureLock);
		return m_done && m_pictures.empty() && when >= (m_lastTaken + 1) / m_rate;
	}

	void Movie::Sound(float* out, int frames)
	{
		std::lock_guard<std::mutex> hold(m_soundLock);
		const int count = int(std::min<size_t>(frames * 2, m_sound.size()));
		for (int i = 0; i < count; ++i)
		{
			out[i] = std::clamp(out[i] + m_sound[i], -1.0f, 1.0f);
		}
		m_sound.erase(m_sound.begin(), m_sound.begin() + count);
		if (m_sound.size() < kSecondOfSound / 2)
		{
			m_room.notify_all();
		}
	}

	// ---- the thread that decodes

	void Movie::Run()
	{
		NameThread("movie");
		SetThreadNice(ThreadNumber(), -10); // before the game that loads meanwhile, but after the sound
		do
		{
			PlayOnce();
		} while (m_loop && !m_stop);
		m_ready = true;
		std::lock_guard<std::mutex> hold(m_pictureLock);
		m_done = true;
	}

	void Movie::PlayOnce()
	{
		VideoDecoder video;
		AdxDecoder adx;
		UsmStream pictures(m_file, m_size, UsmStream::kPictures), sound(m_file, m_size, UsmStream::kSound);
		while (!m_stop)
		{
			ReadSoundAhead(sound, adx);
			if (!WaitForRoom())
			{
				continue;
			}
			UsmStream::Piece piece;
			if (!pictures.Next(piece))
			{
				if (const Picture* const last = video.Last())
				{
					Give(*last);
				}
				break;
			}
			if (piece.rate)
			{
				m_rate = piece.rate / 100.0;
			}
			const Picture* const shown = video.Decode(piece.data, piece.size);
			if (video.Width() && !m_width)
			{
				// the width last: once it is there, both are
				m_height = video.Height();
				m_width = video.Width();
			}
			if (shown)
			{
				Give(*shown);
			}
		}
		ReadRestOfSound(sound, adx);
	}

	// Whether there is room for another picture. When not, it has waited a while, for the sound may need more.
	bool Movie::WaitForRoom()
	{
		std::unique_lock<std::mutex> hold(m_pictureLock);
		if (m_pictures.size() < kPicturesAhead)
		{
			return true;
		}
		m_room.wait_for(hold, std::chrono::milliseconds(20));
		return false;
	}

	void Movie::Give(const Picture& picture)
	{
		std::unique_ptr<Shown> shown(new Shown{m_nextNumber++, picture.width, picture.height, ToBgra(picture)});
		std::unique_lock<std::mutex> hold(m_pictureLock);
		m_pictures.push_back(std::move(shown));
		if (m_pictures.size() >= kPicturesToStart)
		{
			m_ready = true;
		}
	}

	void Movie::ReadSoundAhead(UsmStream& stream, AdxDecoder& decoder)
	{
		for (;;)
		{
			{
				std::lock_guard<std::mutex> hold(m_soundLock);
				if (m_sound.size() > kSecondOfSound)
				{
					return;
				}
			}
			UsmStream::Piece piece;
			if (!stream.Next(piece))
			{
				return;
			}
			std::deque<float> samples;
			decoder.Add(piece.data, piece.size, samples);
			std::lock_guard<std::mutex> hold(m_soundLock);
			m_sound.insert(m_sound.end(), samples.begin(), samples.end());
		}
	}

	// The sound that comes after the last picture.
	void Movie::ReadRestOfSound(UsmStream& stream, AdxDecoder& decoder)
	{
		while (!m_stop && !stream.IsAtEnd())
		{
			{
				std::lock_guard<std::mutex> hold(m_soundLock);
				if (m_sound.size() <= kSecondOfSound)
				{
					UsmStream::Piece piece;
					if (!stream.Next(piece))
					{
						return;
					}
					decoder.Add(piece.data, piece.size, m_sound);
					continue;
				}
			}
			usleep(10000);
		}
	}
} // namespace movie
