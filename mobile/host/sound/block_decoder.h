// What the two kinds of compressed sound have in common: they are unpacked a block at a time.
#pragma once
#include <cstdint>
#include <vector>

namespace sound
{
	class BlockDecoder
	{
	public:
		virtual ~BlockDecoder() = default;

		// The next block is the one with this sample; gives how many samples of it come before that one.
		virtual uint32_t Seek(uint32_t sample) = 0;

		// Fills samples (of all channels in turn) with the next block, or leaves it empty when that one gives nothing.
		// false: there is no more, or it is damaged.
		virtual bool Next(std::vector<float>& samples) = 0;

		// For the test, counted by Vorbis alone: the blocks unpacked, and those of them with data left over or too
		// little.
		unsigned m_blocks = 0, m_blocksNotUsedUp = 0;
	};
} // namespace sound
