#include "limiter.h"
#include "sound.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	float Limiter::Process(float* buffer)
	{
		const float kLoudest = 0.97f;
		float peak = 0;
		for (int i = 0; i < 2 * kBufferFrames; ++i)
		{
			peak = std::max(peak, fabsf(buffer[i]));
		}
		const float wanted = peak > kLoudest ? kLoudest / peak : 1;
		const float from = m_gain;
		const float to = wanted < m_gain ? wanted : std::min(wanted, m_gain + (1 - m_gain) * 0.05f + 0.0005f);
		for (int frame = 0; frame < kBufferFrames; ++frame)
		{
			// (there in a quarter of the buffer)
			const float gain = from + (to - from) * std::min(1.0f, frame * 4.0f / kBufferFrames);
			for (int channel = 0; channel < 2; ++channel)
			{
				float& sample = buffer[frame * 2 + channel];
				sample = std::clamp(sample * gain, -1.0f, 1.0f);
			}
		}
		m_gain = to;
		return peak;
	}
} // namespace sound
