// What a Vorbis sound says once, ahead of its packets: how its blocks are built up. The names are those of the Vorbis
// specification: a "floor" is the rough curve of loudness over the frequencies, a "residue" the fine detail that the
// curve is multiplied with, a "mapping" says which of them each channel uses, and a "mode" is what a packet picks by
// number.
#pragma once
#include "inverse_mdct.h"
#include "vorbis_codebook.h"
#include <cstddef>
#include <vector>

namespace sound
{
	struct VorbisSetup
	{
		// The curve goes in straight lines through points. Their heights come group by group.
		struct Floor
		{
			static const unsigned kMostPoints = 256;

			struct GroupKind
			{
				uint8_t points;         // in such a group
				uint8_t choiceBits;     // which book a height uses: so many bits of a number for the whole group
				uint8_t choiceBook;     // the book of that number
				int16_t heightBooks[8]; // by the choice; -1: that height is 0
			};

			std::vector<uint8_t> groups; // the kind of each
			GroupKind kinds[16];
			int multiplier;                   // of the heights
			std::vector<uint16_t> x;          // of the points; the first two are both ends
			std::vector<uint8_t> byX;         // the points from left to right
			std::vector<uint8_t> left, right; // the nearest points on both sides, among those that came earlier
		};

		// The values come in partitions, each of a class, in up to eight passes that add up.
		struct Residue
		{
			static const unsigned kPasses = 8;

			// 0: the values of a book lie apart; 1: one after the other; 2: the same, with the channels in turn.
			unsigned type;
			unsigned begin, end, partitionSize;
			unsigned classes, classBook;
			std::vector<int16_t> books; // of each class and pass; -1: nothing in that pass
		};

		struct Mapping
		{
			// Pairs of channels that are kept as one with the largest value and one with the difference.
			struct Pair
			{
				uint8_t magnitude, angle;
			};

			std::vector<Pair> pairs;
			std::vector<uint8_t> submapOf;         // for each channel
			std::vector<uint8_t> floors, residues; // for each submap
		};

		struct Mode
		{
			bool isLong; // which of the two block sizes
			uint8_t mapping;
		};

		unsigned channels = 0;
		unsigned blockSize[2] = {}; // the short one, the long one
		InverseMdct transform[2];   // for each block size
		std::vector<Codebook> books;
		std::vector<Floor> floors;
		std::vector<Residue> residues;
		std::vector<Mapping> mappings;
		std::vector<Mode> modes;

		// The block sizes as powers of two. false: damaged, or without the shared code books.
		bool Read(const uint8_t* data, size_t bytes, unsigned channelCount, unsigned shortPower, unsigned longPower,
			const CodebookSet& sharedBooks);

		// How many bits a mode's number has in a packet.
		unsigned ModeBits() const { return BitsIn(uint32_t(modes.size()) - 1); }

	private:
		bool ReadBooks(BitReader& bits, const CodebookSet& sharedBooks);
		void ReadFloor(BitReader& bits, Floor& floor) const;
		bool ReadResidue(BitReader& bits, Residue& residue) const;
		bool ReadMapping(BitReader& bits, Mapping& mapping) const;
		bool ReadModes(BitReader& bits);
	};
} // namespace sound
