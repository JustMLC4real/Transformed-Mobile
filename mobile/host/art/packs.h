// The game's packs: a list (<name>.toc) and its parts (<name>.M00, .M01, ...). Both versions of the game have the same
// kind.
#pragma once
#include "bytes.h"

namespace art
{
	struct PackedFile
	{
		uint32_t part, offset, size;
	};

	// The lists are scrambled with a stretch of the PC version's program; sum: its CRC-32.
	struct KeyPlace
	{
		int64_t offset;
		uint32_t size, sum;
	};

	KeyPlace PlaceOfKey();

	Bytes ReadableList(Bytes toc, const Bytes& key); // without the scrambling
	Bytes ReadFrontendList(const std::string& data); // of the PC version; data: its Data folder, which is beside the program
	bool FindInPack(const Bytes& list, const std::string& path, PackedFile& found);
	std::vector<int64_t> PartSizes(const Bytes& list); // how large each part has to be
} // namespace art
