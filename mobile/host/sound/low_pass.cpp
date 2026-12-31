#include "low_pass.h"
#include "sound.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	namespace
	{
		// The frequency from which on tones get softer, as in the original: straight down to 7000 Hz at 30, then ever
		// more slowly.
		float CutoffOf(float amount)
		{
			return amount < 30 ? 7000 + 433.33334f * (30 - amount) : powf(1.88625f, 16.79744f - amount * 0.0949f);
		}
	} // namespace

	void LowPass::SetAmount(float amount)
	{
		m_amount = amount;
		const float cutoff = CutoffOf(amount);
		const float k = tanf((float)M_PI * std::min(cutoff, 21000.0f) / kSampleRate);
		const float scale = 1 / (1 + 1.41421356f * k + k * k);
		m_b0 = k * k * scale;
		m_b1 = 2 * m_b0;
		m_b2 = m_b0;
		m_a1 = 2 * (k * k - 1) * scale;
		m_a2 = (1 - 1.41421356f * k + k * k) * scale;
	}

	void LowPass::Process(float* samples, int frames, unsigned channels, float amount)
	{
		amount = std::clamp(amount, 0.0f, 100.0f);
		if (amount <= 0.3f)
		{
			m_amount = kOff;
			return;
		}
		if (fabsf(amount - m_amount) > 0.2f)
		{
			SetAmount(amount);
		}
		for (unsigned channel = 0; channel < channels; ++channel)
		{
			float* const state = m_state[channel];
			for (int frame = 0; frame < frames; ++frame)
			{
				const float in = samples[frame * channels + channel];
				const float out = m_b0 * in + state[0];
				state[0] = m_b1 * in - m_a1 * out + state[1];
				state[1] = m_b2 * in - m_a2 * out;
				samples[frame * channels + channel] = out;
			}
		}
	}
} // namespace sound
