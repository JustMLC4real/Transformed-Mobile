// Unpacks Vorbis as Wwise keeps it: packets with their size in front, without the headers and code books that an .ogg
// has. In most sounds Wwise has also taken the bits out of the packets that can be known from the packets around them.
#pragma once
#include "block_decoder.h"
#include "vorbis_setup.h"

namespace sound
{
	struct VorbisStream
	{
		VorbisSetup setup;
		const uint8_t* packets = nullptr;
		const uint8_t* end = nullptr;
		bool hasFullPackets = false; // nothing was taken out of them
	};

	class VorbisDecoder : public BlockDecoder
	{
	public:
		explicit VorbisDecoder(const VorbisStream& stream);
		uint32_t Seek(uint32_t sample) override;
		bool Next(std::vector<float>& samples) override;

	private:
		// How this block fades in and out depends on the size of the blocks around it.
		struct Block
		{
			unsigned size;
			bool isLong, isPreviousLong, isNextLong;
			const VorbisSetup::Mapping* mapping;
		};

		struct Channel
		{
			std::vector<float> spectrum; // first the residue, then with the floor's curve
			int heights[VorbisSetup::Floor::kMostPoints];
			bool isPointUsed[VorbisSetup::Floor::kMostPoints];
			bool isSilent;
			bool hasResidue;
		};

		bool ReadHead(BitReader& bits, Block& block) const;
		unsigned SizeOfPacket(const uint8_t* packet, unsigned bytes) const;
		const VorbisSetup::Floor& FloorOf(const Block& block, unsigned channel) const;

		bool ReadHeights(BitReader& bits, const VorbisSetup::Floor& floor, Channel& channel) const;
		static void UnpackHeights(const VorbisSetup::Floor& floor, unsigned points, Channel& channel);
		static void MultiplyByCurve(const VorbisSetup::Floor& floor, Channel& channel);

		void ReadResidues(BitReader& bits, const Block& block, Channel* channels) const;
		void ReadResidue(BitReader& bits, const VorbisSetup::Residue& residue, const std::vector<Channel*>& channels,
			unsigned half) const;
		bool ReadPartition(BitReader& bits, const VorbisSetup::Residue& residue, const Codebook& book, unsigned begin,
			unsigned channel, const std::vector<Channel*>& channels) const;

		void MakeSamples(const Block& block, Channel* channels, std::vector<float>& samples);
		void ApplyWindow(const Block& block);

		const VorbisStream& m_stream;
		const uint8_t* m_packet;       // the next one
		unsigned m_previousSize = 0;   // of the block before; 0: this is the first
		std::vector<float> m_wave;     // the block that is being made
		std::vector<float> m_tails[2]; // for each channel the second half of the block before, which overlaps this one
		bool m_isDamaged = false;
	};
} // namespace sound
