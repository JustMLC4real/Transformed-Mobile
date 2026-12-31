#include "ima_adpcm.h"
#include <algorithm>

namespace sound
{
	namespace
	{
		const int kLastStep = 88;
		// clang-format off
		const int16_t kSteps[kLastStep + 1] = {
			7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
			118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
			1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
			6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
			32767};
		// clang-format on
		const int8_t kStepChange[8] = {-1, -1, -1, -1, 2, 4, 6, 8}; // by the size of the difference

		float ToFloat(int sample)
		{
			return sample / 32768.0f;
		}
	} // namespace

	ImaDecoder::ImaDecoder(const uint8_t* data, size_t size, unsigned channels)
		: m_data(data), m_size(size), m_channels(channels)
	{
	}

	uint32_t ImaDecoder::Seek(uint32_t sample)
	{
		m_block = sample / kImaBlockSamples;
		return sample % kImaBlockSamples;
	}

	bool ImaDecoder::Next(std::vector<float>& samples)
	{
		const size_t blockBytes = kImaBlockBytes * m_channels;
		if (size_t(m_block + 1) * blockBytes > m_size)
		{
			return false;
		}
		samples.resize(kImaBlockSamples * m_channels);
		for (unsigned channel = 0; channel < m_channels; ++channel)
		{
			DecodeChannel(m_data + m_block * blockBytes + channel * kImaBlockBytes, &samples[channel]);
		}
		++m_block;
		return true;
	}

	// The block begins with its first sample (16 bits) and the number of the first step.
	void ImaDecoder::DecodeChannel(const uint8_t* block, float* to) const
	{
		int sample = int16_t(block[0] | block[1] << 8);
		int stepNumber = std::min<int>(block[2], kLastStep);
		to[0] = ToFloat(sample);
		for (unsigned i = 1; i < kImaBlockSamples; ++i)
		{
			const bool isHighHalf = (i - 1) & 1;
			const int code = block[4 + (i - 1) / 2] >> (isHighHalf ? 4 : 0) & 15;
			const int step = kSteps[stepNumber];
			int difference = step >> 3;
			if (code & 1)
			{
				difference += step >> 2;
			}
			if (code & 2)
			{
				difference += step >> 1;
			}
			if (code & 4)
			{
				difference += step;
			}
			sample = std::clamp(code & 8 ? sample - difference : sample + difference, -32768, 32767);
			stepNumber = std::clamp(stepNumber + kStepChange[code & 7], 0, kLastStep);
			to[i * m_channels] = ToFloat(sample);
		}
	}
} // namespace sound
