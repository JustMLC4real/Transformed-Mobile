// Makes a sound duller: takes its high tones away.
#pragma once

namespace sound
{
	class LowPass
	{
	public:
		// amount: Wwise's, 0 (nothing) to 100. Works on the frames themselves, the channels in turn.
		void Process(float* samples, int frames, unsigned channels, float amount);

		float Amount() const { return m_amount; }

	private:
		void SetAmount(float amount);

		static constexpr float kOff = -1;

		float m_amount = kOff;
		float m_a1 = 0, m_a2 = 0, m_b0 = 0, m_b1 = 0, m_b2 = 0; // a second-order filter (Butterworth)
		float m_state[2][2] = {};                               // for each channel
	};
} // namespace sound
