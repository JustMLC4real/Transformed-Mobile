// Plays a wave at any speed, and repeats it as often as asked.
#pragma once
#include "wave.h"
#include <memory>
#include <vector>

namespace sound
{
	class PitchedReader
	{
	public:
		static const unsigned kEndless = 0;

		explicit PitchedReader(std::shared_ptr<const Wave> wave);

		const Wave& GetWave() const { return m_reader.GetWave(); }

		void SetTimesToPlay(unsigned times) { m_timesToPlay = times; } // kEndless, or 1 and more

		// Only the wave's own loop is repeated, when it has one.
		void UseLoopOfWave();

		// Fills out with frames, each of them step samples further on in the wave; gives how many there were. isOver:
		// the end was reached. The value is between the samples by a curve (Catmull-Rom) through the four around it.
		int Read(double step, int frames, float* out, bool& isOver);

		void Seek(uint32_t sample);    // within the time that it is playing
		void Restart(uint32_t sample); // the same, also when it was over

		// For a sound that went on without being heard: whether it would be over, and going to where it would be.
		bool IsOverAfter(double samples) const;
		void SkipAhead(double samples);

	private:
		void ReadAhead(size_t frames);

		WaveReader m_reader;
		unsigned m_timesToPlay = 1; // counts down to the last time
		uint32_t m_loopBegin = 0, m_loopEnd;
		std::vector<float> m_ahead; // samples that were read and may still be needed, one frame before m_position first
		double m_position = 0;      // in m_ahead, in frames
		bool m_isReadToEnd = false;
	};
} // namespace sound
