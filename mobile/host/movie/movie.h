// Plays the game's movies (.usm). A thread of its own decodes them a few pictures ahead; whoever shows and plays them
// says what moment of the movie it is. In movie/: the file (usm), its pictures (video) and its sound (adx).
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace movie
{
	class AdxDecoder;
	struct Picture;
	class UsmStream;

	class Movie
	{
	public:
		std::atomic<bool> m_ready{false}; // the first pictures are there, so it can start
		int m_width = 0, m_height = 0;    // 0 until the first picture
		std::atomic<double> m_rate{30};   // pictures a second

		Movie();
		~Movie();

		bool Open(const char* path, bool loop);

		// Whether there is a new picture to be shown at this moment of the movie (in seconds).
		bool Due(double when);

		// Writes the next picture when it is due, as BGRA; false when it isn't. One is left out only when the one after it
		// is due at tooLate already. to: nullptr passes it over.
		bool Take(double when, double tooLate, uint8_t* to, int pitch);

		// Whether everything has been shown.
		bool Over(double when);

		// Adds the sound of the next frames to out: left, right, left, ... It comes at its own rate, 48000 a second.
		void Sound(float* out, int frames);

	private:
		struct Shown;

		void Run();
		void PlayOnce();
		void ReadSoundAhead(UsmStream& stream, AdxDecoder& decoder);
		void ReadRestOfSound(UsmStream& stream, AdxDecoder& decoder);
		bool WaitForRoom();
		void Give(const Picture& picture);

		const uint8_t* m_file = nullptr;
		size_t m_size = 0;
		bool m_loop = false;
		std::atomic<bool> m_stop{false};
		std::thread m_thread;
		std::condition_variable m_room; // a picture or sound was taken: there is room for more

		std::mutex m_pictureLock;
		std::deque<std::unique_ptr<Shown>> m_pictures; // in the order in which they are shown
		int m_nextNumber = 0;                          // counts on when the movie starts again
		int m_lastTaken = -1;
		bool m_done = false; // all of it is decoded

		std::mutex m_soundLock;
		std::deque<float> m_sound;
	};
} // namespace movie
