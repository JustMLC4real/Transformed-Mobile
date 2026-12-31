// IMA ADPCM as Wwise keeps it: four bits for each sample, which say how much it differs from the one before. A block
// has 64 samples in 36 bytes for each channel: first those of the left channel, then those of the right one.
#pragma once
#include "block_decoder.h"
#include <cstddef>

namespace sound
{
	const unsigned kImaBlockBytes = 36, kImaBlockSamples = 64; // of one channel

	class ImaDecoder : public BlockDecoder
	{
	public:
		ImaDecoder(const uint8_t* data, size_t size, unsigned channels);
		uint32_t Seek(uint32_t sample) override;
		bool Next(std::vector<float>& samples) override;

	private:
		void DecodeChannel(const uint8_t* block, float* to) const;

		const uint8_t* const m_data;
		const size_t m_size;
		const unsigned m_channels;
		uint32_t m_block = 0; // the next one's number
	};
} // namespace sound
