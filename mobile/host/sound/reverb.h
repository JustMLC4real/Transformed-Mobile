// The echo of a room, in the place of Wwise's RoomVerb and MatrixReverb: eight delays that feed each other.
#pragma once
#include "objects.h"
#include <vector>

namespace sound
{
	class Reverb
	{
	public:
		Reverb() = default; // gives nothing
		explicit Reverb(const Effect& effect);

		// Adds the echo of a sound with one channel to one with two.
		void Process(const std::vector<float>& in, float* out);

	private:
		static const int kLines = 8;

		struct Line
		{
			std::vector<float> samples;
			unsigned position = 0;
			float damped = 0; // the last sample that came out, without its high tones
			float feedback = 0;
		};

		void Make(float seconds, float highToneRatio, float gain, float delayMilliseconds);
		void Add(const float* in, float* out);

		Line m_lines[kLines];
		float m_damping = 0.3f;
		float m_gain = 0;
		std::vector<float> m_delay; // before the echo begins
		unsigned m_delayPosition = 0;
		float m_secondsLeft = 0; // after which there is nothing to be heard any more
	};
} // namespace sound
