#include "reverb.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sound
{
	namespace
	{
		const float kLongest = 15;        // seconds that an echo is worked out after the last sound
		const float kInaudible = 0.0001f; // -80 dB

		float SettingAt(const Effect& effect, size_t offset)
		{
			float value = 0;
			if (offset + sizeof(value) <= effect.settings.size())
			{
				memcpy(&value, &effect.settings[offset], sizeof(value));
			}
			return value;
		}
	} // namespace

	Reverb::Reverb(const Effect& effect)
	{
		const uint32_t kMatrixReverb = 0x73, kRoomVerb = 0x76;
		// Where the settings are, in the game's version of Wwise. A RoomVerb has twenty numbers (the time at 0, the
		// high tones at 4, its levels last: the first echoes' at 72 and the echo's at 76), then a byte and a whole
		// number, and the delay at 85. A MatrixReverb has the time, the high tones, a whole number, the level of the
		// sound itself at 12 and the echo's at 16. The game's Init bank has three and two of them: echoes of -20, -21.5
		// and -96 dB, and of -40 and -55 dB.
		const size_t kSeconds = 0, kHighTones = 4;
		const size_t kMatrixEchoLevel = 16;
		const size_t kRoomFirstEchoesLevel = 72, kRoomEchoLevel = 76, kRoomDelay = 85; // the louder of the two counts
		const auto setting = [&](size_t offset)
		{
			return SettingAt(effect, offset);
		};
		const uint32_t kind = effect.plugin >> 16;
		if (kind == kRoomVerb)
		{
			const float gain = std::max(ToGain(setting(kRoomFirstEchoesLevel)), ToGain(setting(kRoomEchoLevel)));
			Make(setting(kSeconds), setting(kHighTones), gain, setting(kRoomDelay));
		}
		else if (kind == kMatrixReverb)
		{
			Make(setting(kSeconds), 1 / std::max(0.1f, setting(kHighTones)), ToGain(setting(kMatrixEchoLevel)), 0);
		}
	}

	// seconds: until it is 60 dB softer. highToneRatio: how many times faster that goes for high tones.
	void Reverb::Make(float seconds, float highToneRatio, float gain, float delayMilliseconds)
	{
		// (prime numbers: the echoes of the lines never fall together)
		static const int kLengths[kLines] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797};
		seconds = std::clamp(seconds, 0.1f, 12.0f);
		float energy = 0;
		for (int i = 0; i < kLines; ++i)
		{
			Line& line = m_lines[i];
			line.samples.assign(kLengths[i], 0);
			line.feedback = powf(10, -3.0f * kLengths[i] / (seconds * kSampleRate));
			energy += 1 / (1 - line.feedback * line.feedback);
		}
		m_damping = std::clamp(1 - 1 / std::max(1.0f, highToneRatio), 0.05f, 0.8f);
		m_gain = gain < kInaudible ? 0 : gain * sqrtf(8 / energy); // (the bank switches an echo off with -96 dB)
		m_delay.assign(std::max<int64_t>(1, ToFrames(std::min(delayMilliseconds, 500.0f))), 0);
	}

	void Reverb::Process(const std::vector<float>& in, float* out)
	{
		if (std::any_of(in.begin(), in.end(), [](float sample) { return sample != 0; }))
		{
			m_secondsLeft = kLongest;
		}
		if (m_secondsLeft > 0 && m_gain > 0)
		{
			Add(in.data(), out);
			m_secondsLeft -= kBufferFrames / float(kSampleRate);
		}
	}

	void Reverb::Add(const float* in, float* out)
	{
		for (int frame = 0; frame < kBufferFrames; ++frame)
		{
			const float sample = m_delay[m_delayPosition];
			m_delay[m_delayPosition] = in[frame];
			if (++m_delayPosition == m_delay.size())
			{
				m_delayPosition = 0;
			}

			float echoes[kLines], sum = 0;
			for (int i = 0; i < kLines; ++i)
			{
				Line& line = m_lines[i];
				line.damped += (line.samples[line.position] - line.damped) * (1 - m_damping);
				echoes[i] = line.damped * line.feedback;
				sum += echoes[i];
			}
			sum *= 0.25f;
			for (int i = 0; i < kLines; ++i)
			{
				Line& line = m_lines[i];
				line.samples[line.position] = sample + echoes[i] - sum;
				if (++line.position == line.samples.size())
				{
					line.position = 0;
				}
			}
			out[frame * 2] += (echoes[0] - echoes[2] + echoes[4] - echoes[6]) * 0.5f * m_gain;
			out[frame * 2 + 1] += (echoes[1] - echoes[3] + echoes[5] - echoes[7]) * 0.5f * m_gain;
		}
	}
} // namespace sound
