#include "packs.h"
#include "program_keys.h"
#include <algorithm>
#include <cstdio>
#include <zlib.h>

namespace art
{
	namespace
	{
		const int kDeepest = 20;

		// The list is a tree of these.
		struct Entry
		{
			Id name;
			bool isFolder;
			uint32_t part;
			uint32_t offset; // of a folder: the number of the first entry in it
			uint32_t size;   // of a folder: how many there are
			uint32_t nameText;
		};

		Entry ReadEntry(const Bytes& list, uint32_t number)
		{
			const size_t at = ReadU32(list, 20) + 24ull * number;
			Entry entry;
			entry.name = ReadU32(list, at);
			entry.isFolder = ReadU32(list, at + 4) & 1;
			entry.part = ReadU32(list, at + 8);
			entry.offset = ReadU32(list, at + 12);
			entry.size = ReadU32(list, at + 16);
			entry.nameText = ReadU32(list, at + 20);
			return entry;
		}

		// Some packs have the names as texts, the others only their hashes.
		std::string NameOf(const Bytes& list, const Entry& entry)
		{
			const uint32_t texts = ReadU32(list, 24);
			if (texts)
			{
				return ReadText(list, size_t(texts) + entry.nameText);
			}
			char hash[12];
			snprintf(hash, sizeof(hash), "%08x", entry.name);
			return hash;
		}

		bool FindUnder(const Bytes& list, uint32_t number, const std::string& folder, const std::string& wanted,
			int depth, PackedFile& found)
		{
			const Entry entry = ReadEntry(list, number);
			std::string path;
			if (number)
			{
				path = folder.empty() ? NameOf(list, entry) : folder + '/' + NameOf(list, entry);
			}
			if (!entry.isFolder)
			{
				found = {entry.part, entry.offset, entry.size};
				return path == wanted;
			}
			if (depth > kDeepest || wanted.compare(0, path.size(), path))
			{
				return false;
			}
			for (uint32_t i = 0; i < entry.size; ++i)
			{
				const uint32_t child = entry.offset + i;
				if (child && FindUnder(list, child, path, wanted, depth + 1, found))
				{
					return true;
				}
			}
			return false;
		}

		void MeasureUnder(const Bytes& list, uint32_t number, int depth, std::vector<int64_t>& sizes)
		{
			const Entry entry = ReadEntry(list, number);
			if (!entry.isFolder)
			{
				if (entry.part > 99)
				{
					Fail("not a pack");
				}
				if (sizes.size() <= entry.part)
				{
					sizes.resize(entry.part + 1);
				}
				sizes[entry.part] = std::max(sizes[entry.part], int64_t(entry.offset) + entry.size);
				return;
			}
			if (depth > kDeepest || entry.size > list.size())
			{
				Fail("not a pack");
			}
			for (uint32_t i = 0; i < entry.size; ++i)
			{
				if (entry.offset + i)
				{
					MeasureUnder(list, entry.offset + i, depth + 1, sizes);
				}
			}
		}
	} // namespace

	KeyPlace PlaceOfKey()
	{
		return {kPackKey.start, kPackKey.size, kPackKey.sum};
	}

	Bytes ReadableList(Bytes toc, const Bytes& key)
	{
		if (key.size() != kPackKey.size || crc32(0, key.data(), kPackKey.size) != kPackKey.sum)
		{
			Fail("not the key of the packs");
		}
		for (size_t i = 0; i < toc.size(); ++i)
		{
			const uint8_t mask = key[i % kPackKey.size];
			toc[i] ^= uint8_t(mask << 4 | mask >> 4);
		}
		return toc;
	}

	Bytes ReadFrontendList(const std::string& data)
	{
		const Bytes key = ReadFile(data + "/../ASN_App_PcDx9_Final.exe", kPackKey.start, kPackKey.size);
		return ReadableList(ReadFile(data + "/Frontend.toc"), key);
	}

	bool FindInPack(const Bytes& list, const std::string& path, PackedFile& found)
	{
		return FindUnder(list, 0, "", path, 0, found);
	}

	std::vector<int64_t> PartSizes(const Bytes& list)
	{
		std::vector<int64_t> sizes;
		MeasureUnder(list, 0, 0, sizes);
		return sizes;
	}
} // namespace art
