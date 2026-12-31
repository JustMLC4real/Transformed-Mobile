// How ADX is laid out: a head, and then for each channel in turn a block of 18 bytes that holds 32 samples.
#include "adx.h"
#include "bits.h"
#include <algorithm>
#include <cmath>

namespace movie
{
	namespace
	{
		const int kBlockBytes = 18, kBlockSamples = 32;
		const int kHeadBytes = 16; // as far as it is needed to know its length
		const int kFirst = 0x80;   // the first byte of the head, and of the block after the last one
	} // namespace

	void AdxDecoder::Add(const uint8_t* data, size_t size, std::deque<float>& samples)
	{
		m_waiting.insert(m_waiting.end(), data, data + size);
		if (!m_channels && !ReadHead())
		{
			return;
		}
		size_t at = 0;
		const size_t step = kBlockBytes * m_channels;
		for (; at + step <= m_waiting.size(); at += step)
		{
			if (m_waiting[at] & kFirst)
			{
				at = m_waiting.size();
				break;
			}
			float decoded[2][kBlockSamples] = {};
			for (int channel = 0; channel < m_channels; ++channel)
			{
				DecodeBlock(&m_waiting[at + channel * kBlockBytes], m_memory[channel & 1], decoded[channel & 1]);
			}
			const float* const left = decoded[0];
			const float* const right = decoded[m_channels > 1];
			for (int i = 0; i < kBlockSamples; ++i)
			{
				samples.push_back(left[i]);
				samples.push_back(right[i]);
			}
		}
		m_waiting.erase(m_waiting.begin(), m_waiting.begin() + std::min(at, m_waiting.size()));
	}

	// Takes the head from what is waiting. False: it isn't there wholly yet, or this isn't ADX.
	bool AdxDecoder::ReadHead()
	{
		if (m_waiting.size() < kHeadBytes)
		{
			return false;
		}
		const uint8_t* const head = m_waiting.data();
		const size_t size = 4 + ReadBig16(head + 2);
		if (m_waiting.size() < size)
		{
			return false;
		}
		const int kind = head[4]; // 3: the usual one, with one prediction for the whole sound
		if (head[0] != kFirst || kind != 3 || head[5] != kBlockBytes)
		{
			m_waiting.clear();
			return false;
		}
		m_channels = head[7];
		m_rate = ReadBig32(head + 8);
		m_sampleCount = ReadBig32(head + 12);
		MakePrediction(ReadBig16(head + 16));
		m_waiting.erase(m_waiting.begin(), m_waiting.begin() + size);
		return true;
	}

	// The two weights of the prediction follow from the frequency (Hz) above which the sound was filtered.
	void AdxDecoder::MakePrediction(int cutoff)
	{
		const double a = sqrt(2.0) - cos(2 * M_PI * cutoff / m_rate);
		const double b = sqrt(2.0) - 1;
		const double c = (a - sqrt((a + b) * (a - b))) / b;
		m_partOfLast = int(floor(c * 8192));
		m_partOfBeforeLast = int(floor(-c * c * 4096));
	}

	void AdxDecoder::DecodeBlock(const uint8_t* block, Memory& memory, float* samples) const
	{
		const int scale = (ReadBig16(block) & 0x1fff) + 1;
		for (int i = 0; i < kBlockSamples; ++i)
		{
			const int pair = block[2 + i / 2];
			int error = i & 1 ? pair & 15 : pair >> 4;
			if (error & 8)
			{
				error -= 16;
			}
			const int prediction = (m_partOfLast * memory.last + m_partOfBeforeLast * memory.beforeLast) >> 12;
			const int sample = std::clamp(error * scale + prediction, -32768, 32767);
			memory.beforeLast = memory.last;
			memory.last = sample;
			samples[i] = sample / 32768.0f;
		}
	}
} // namespace movie
