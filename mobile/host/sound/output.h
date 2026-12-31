// Where the sound goes that the engine makes, a buffer at a time: to the speaker (speaker.h). For tests it can also go
// to a file, or nowhere, in the same time as if it were heard.
#pragma once
#include "speaker.h"
#include <atomic>
#include <cstdio>

namespace sound
{
	class Output
	{
	public:
		// file: gets what isn't played (48000 Hz, stereo, 16 bits); null: none. It stays the caller's.
		// mostBehind: when nothing is played, how many seconds it may be late and still catch up.
		void Start(bool isPlayed, FILE* file, double mostBehind);

		// Before each buffer: opens the speaker, again when it was lost.
		void KeepOpen();

		// Returns when it is time for the next buffer.
		void Write(const float* samples);

		void Close();          // until KeepOpen
		void FinishAndClose(); // lets be heard what was written

		// Has the speaker opened again. From any thread.
		void SetLost() { m_isLost = true; }

		// How many times the speaker had nothing to play.
		int Gaps() const;

	private:
		void WriteToFile(const float* samples);
		void WaitForTime();

		bool m_isPlayed = false;
		FILE* m_file = nullptr;
		double m_mostBehind = 0;
		std::unique_ptr<Speaker> m_speaker;
		std::atomic<bool> m_isLost{false}; // e.g. headphones were put in or taken out
		int m_buffersToNextTry = 0;
		int m_gapsBefore = 0; // of speakers that were lost
		double m_due = 0;     // when the next buffer would be played
	};
} // namespace sound
