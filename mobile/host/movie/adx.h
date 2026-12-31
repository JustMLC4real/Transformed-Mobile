// The movies' sound: CRI's ADX, which predicts each sample from the two before it and stores what was wrong in 4 bits.
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace movie
{
	class AdxDecoder
	{
	public:
		// Takes in the next piece of the data, of any length, and adds the samples it gives: left, right, left, ...
		// Mono sound comes out on both sides.
		void Add(const uint8_t* data, size_t size, std::deque<float>& samples);

		// 0 until enough has come in to know them.
		int Channels() const { return m_channels; }

		int Rate() const { return m_rate; } // samples a second

		uint32_t SampleCount() const { return m_sampleCount; } // of each channel, in the whole movie

	private:
		struct Memory // of a channel: its last two samples
		{
			int last = 0, beforeLast = 0;
		};

		bool ReadHead();
		void MakePrediction(int cutoff);
		void DecodeBlock(const uint8_t* block, Memory& memory, float* samples) const;

		std::vector<uint8_t> m_waiting; // what came in and isn't decoded yet
		int m_channels = 0, m_rate = 0;
		uint32_t m_sampleCount = 0;
		int m_partOfLast = 0, m_partOfBeforeLast = 0; // in 4096ths
		Memory m_memory[2];
	};
} // namespace movie
