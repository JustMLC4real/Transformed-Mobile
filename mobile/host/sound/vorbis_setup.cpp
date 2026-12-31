#include "vorbis_setup.h"
#include <algorithm>
#include <numeric>

namespace sound
{
	bool VorbisSetup::Read(const uint8_t* data, size_t bytes, unsigned channelCount, unsigned shortPower,
		unsigned longPower, const CodebookSet& sharedBooks)
	{
		channels = channelCount;
		blockSize[0] = 1u << shortPower;
		blockSize[1] = 1u << longPower;
		transform[0].Make(blockSize[0]);
		transform[1].Make(blockSize[1]);

		BitReader bits(data, bytes);
		if (!ReadBooks(bits, sharedBooks))
		{
			return false;
		}
		floors.resize(bits.Take(6) + 1);
		for (Floor& floor : floors)
		{
			ReadFloor(bits, floor);
		}
		residues.resize(bits.Take(6) + 1);
		for (Residue& residue : residues)
		{
			if (!ReadResidue(bits, residue))
			{
				return false;
			}
		}
		mappings.resize(bits.Take(6) + 1);
		for (Mapping& mapping : mappings)
		{
			if (!ReadMapping(bits, mapping))
			{
				return false;
			}
		}
		return ReadModes(bits) && !bits.IsPastEnd();
	}

	bool VorbisSetup::ReadBooks(BitReader& bits, const CodebookSet& sharedBooks)
	{
		books.resize(bits.Take(8) + 1);
		for (Codebook& book : books)
		{
			const unsigned number = bits.Take(10);
			const std::vector<uint32_t>& offsets = sharedBooks.offsets;
			if (number + 1 >= offsets.size())
			{
				return false;
			}
			BitReader bookBits(sharedBooks.data + offsets[number], offsets[number + 1] - offsets[number]);
			if (!book.Read(bookBits) || bookBits.IsPastEnd())
			{
				return false;
			}
		}
		return true;
	}

	void VorbisSetup::ReadFloor(BitReader& bits, Floor& floor) const
	{
		floor.groups.resize(bits.Take(5));
		int lastKind = -1;
		for (uint8_t& kind : floor.groups)
		{
			kind = uint8_t(bits.Take(4));
			lastKind = std::max<int>(lastKind, kind);
		}
		for (int i = 0; i <= lastKind; ++i)
		{
			Floor::GroupKind& kind = floor.kinds[i];
			kind.points = uint8_t(bits.Take(3) + 1);
			kind.choiceBits = uint8_t(bits.Take(2));
			kind.choiceBook = kind.choiceBits ? uint8_t(bits.Take(8)) : 0;
			for (int choice = 0; choice < 1 << kind.choiceBits; ++choice)
			{
				kind.heightBooks[choice] = int16_t(int(bits.Take(8)) - 1);
			}
		}

		floor.multiplier = int(bits.Take(2)) + 1;
		const unsigned xBits = bits.Take(4);
		floor.x = {0, uint16_t(1u << xBits)};
		for (uint8_t kind : floor.groups)
		{
			for (int i = 0; i < floor.kinds[kind].points; ++i)
			{
				floor.x.push_back(uint16_t(bits.Take(xBits)));
			}
		}

		const std::vector<uint16_t>& x = floor.x;
		floor.byX.resize(x.size());
		std::iota(floor.byX.begin(), floor.byX.end(), uint8_t(0));
		std::sort(floor.byX.begin(), floor.byX.end(), [&](uint8_t a, uint8_t b) { return x[a] < x[b]; });
		floor.left.assign(x.size(), 0);
		floor.right.assign(x.size(), 1);
		for (size_t i = 2; i < x.size(); ++i)
		{
			uint8_t &left = floor.left[i], &right = floor.right[i];
			for (size_t earlier = 0; earlier < i; ++earlier)
			{
				if (x[earlier] < x[i] && x[earlier] > x[left])
				{
					left = uint8_t(earlier);
				}
				if (x[earlier] > x[i] && x[earlier] < x[right])
				{
					right = uint8_t(earlier);
				}
			}
		}
	}

	bool VorbisSetup::ReadResidue(BitReader& bits, Residue& residue) const
	{
		residue.type = bits.Take(2);
		residue.begin = bits.Take(24);
		residue.end = bits.Take(24);
		residue.partitionSize = bits.Take(24) + 1;
		residue.classes = bits.Take(6) + 1;
		residue.classBook = bits.Take(8);
		std::vector<unsigned> passesOfClass(residue.classes); // a bit for each pass that has something
		for (unsigned& passes : passesOfClass)
		{
			passes = bits.Take(3);
			if (bits.Take(1))
			{
				passes |= bits.Take(5) << 3;
			}
		}
		residue.books.assign(residue.classes * Residue::kPasses, -1);
		for (size_t i = 0; i < residue.books.size(); ++i)
		{
			if (passesOfClass[i / Residue::kPasses] >> i % Residue::kPasses & 1)
			{
				residue.books[i] = int16_t(bits.Take(8));
			}
		}
		return residue.classBook < books.size();
	}

	bool VorbisSetup::ReadMapping(BitReader& bits, Mapping& mapping) const
	{
		const unsigned submaps = bits.Take(1) ? bits.Take(4) + 1 : 1;
		if (bits.Take(1))
		{
			mapping.pairs.resize(bits.Take(8) + 1);
			const unsigned channelBits = BitsIn(channels - 1);
			for (Mapping::Pair& pair : mapping.pairs)
			{
				pair.magnitude = uint8_t(bits.Take(channelBits));
				pair.angle = uint8_t(bits.Take(channelBits));
			}
		}
		bits.Skip(2); // not used by the format
		mapping.submapOf.assign(channels, 0);
		if (submaps > 1)
		{
			for (uint8_t& submap : mapping.submapOf)
			{
				submap = uint8_t(bits.Take(4));
			}
		}
		for (unsigned i = 0; i < submaps; ++i)
		{
			bits.Skip(8); // not used by the format
			mapping.floors.push_back(uint8_t(bits.Take(8)));
			mapping.residues.push_back(uint8_t(bits.Take(8)));
			if (mapping.floors[i] >= floors.size() || mapping.residues[i] >= residues.size())
			{
				return false;
			}
		}
		return true;
	}

	bool VorbisSetup::ReadModes(BitReader& bits)
	{
		modes.resize(bits.Take(6) + 1);
		for (Mode& mode : modes)
		{
			mode.isLong = bits.Take(1);
			mode.mapping = uint8_t(bits.Take(8));
			if (mode.mapping >= mappings.size())
			{
				return false;
			}
		}
		return true;
	}
} // namespace sound
