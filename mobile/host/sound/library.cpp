#include "library.h"
#include "bank_reader.h"
#include "wave.h"
#include <algorithm>
#include <cstring>

namespace sound
{
	namespace
	{
		template <class Objects>
		auto Find(const Objects& objects, Id id) -> decltype(objects.begin()->second.get())
		{
			const auto found = objects.find(id);
			return found == objects.end() ? nullptr : found->second.get();
		}
	} // namespace

	std::shared_ptr<const Wave> OpenWave(const Media& media, const CodebookSet& books)
	{
		const auto wave = std::make_shared<Wave>();
		const uint8_t* data = media.data;
		if (media.package)
		{
			wave->part = media.package->Part(media.offset, media.size);
			data = wave->part ? wave->part->Data() : nullptr;
		}
		if (!data || !wave->Open(data, media.size, books))
		{
			return nullptr;
		}
		ReadAhead(data, media.size); // so that the sound thread doesn't have to wait for it
		return wave;
	}

	// The begin of a package, with all its tables.
	struct Library::Head
	{
		const uint8_t* data;
		size_t size;

		uint32_t U32(size_t offset) const
		{
			uint32_t value = 0;
			if (offset + 4 <= size)
			{
				memcpy(&value, data + offset, 4);
			}
			return value;
		}
	};

	// A package begins with three tables: the languages, the banks and the sounds. Each says first how much it has.
	struct Library::PackageTable
	{
		struct Entry
		{
			Id id, language;
			size_t offset, size;
		};

		const std::shared_ptr<const PackageFile>& file;
		const Head& head;
		size_t offset;

		uint32_t Count() const { return head.U32(offset); }

		Entry At(uint32_t number) const // of the banks and the sounds
		{
			const size_t entry = offset + 4 + number * 20;
			const size_t blockSize = std::max(1u, head.U32(entry + 4));
			return {head.U32(entry), head.U32(entry + 16), head.U32(entry + 12) * blockSize, head.U32(entry + 8)};
		}
	};

	bool Library::AddPackage(const std::string& path)
	{
		const auto file = std::make_shared<const PackageFile>(path);
		const size_t kBeforeTables = 32;
		const std::shared_ptr<const FilePart> begin = file->Part(0, kBeforeTables);
		if (!begin || memcmp(begin->Data(), "AKPK", 4))
		{
			return false;
		}
		const uint32_t headSize = Head{begin->Data(), kBeforeTables}.U32(4);
		const size_t wholeHead = std::min(size_t(headSize) + 8, file->Size()); // (its name and its size don't count)
		const std::shared_ptr<const FilePart> headPart = file->Part(0, wholeHead);
		if (!headPart)
		{
			return false;
		}
		const Head head = {headPart->Data(), wholeHead};
		const uint32_t languagesSize = head.U32(12), banksSize = head.U32(16), mediaSize = head.U32(20);
		const bool hasFourthTable = languagesSize + banksSize + mediaSize + 16 < headSize; // (its size is also there)
		const PackageTable languageTable{file, head, hasFourthTable ? 28u : 24u};
		const PackageTable bankTable{file, head, languageTable.offset + languagesSize};
		const PackageTable mediaTable{file, head, bankTable.offset + banksSize};

		AddLanguages(languageTable);
		for (uint32_t i = 0, count = bankTable.Count(); i < count; ++i)
		{
			AddBank(bankTable, i);
		}
		for (uint32_t i = 0, count = mediaTable.Count(); i < count; ++i)
		{
			AddMedia(mediaTable, i);
		}
		return true;
	}

	// The names are in letters of 8 or of 16 bits.
	void Library::AddLanguages(const PackageTable& table)
	{
		const uint32_t kMost = 64;
		const Head& file = table.head;
		for (uint32_t i = 0, count = std::min(kMost, table.Count()); i < count; ++i)
		{
			const size_t entry = table.offset + 4 + i * 8;
			const size_t start = table.offset + file.U32(entry);
			std::string name;
			if (start + 2 < file.size && file.data[start + 1])
			{
				name = reinterpret_cast<const char*>(file.data) + start;
			}
			else
			{
				for (size_t at = start; at + 1 < file.size && file.data[at]; at += 2)
				{
					name += char(file.data[at]);
				}
			}
			languages[name] = file.U32(entry + 4);
		}
	}

	void Library::AddBank(const PackageTable& table, uint32_t number)
	{
		const PackageTable::Entry entry = table.At(number);
		const auto known = banks.find(entry.id);
		if (known != banks.end() && known->second)
		{
			return;
		}
		const std::shared_ptr<const FilePart> part = table.file->Part(entry.offset, entry.size);
		if (!part)
		{
			++misreadObjects;
			return;
		}
		std::unique_ptr<Bank>& bank = banks[entry.id];
		bank = std::make_unique<Bank>();
		bank->id = entry.id;
		bank->language = entry.language;
		bank->part = part;
		bank->data = part->Data();
		bank->size = entry.size;
		BankReader(*this, *bank).Read();
	}

	void Library::AddMedia(const PackageTable& table, uint32_t number)
	{
		const PackageTable::Entry entry = table.At(number);
		if (entry.offset + entry.size > table.file->Size())
		{
			++misreadObjects;
			return;
		}
		const auto known = packageMedia.equal_range(entry.id);
		for (auto media = known.first; media != known.second; ++media)
		{
			if (media->second.language == entry.language)
			{
				return; // (a mod's package came before the game's)
			}
		}
		packageMedia.insert({entry.id, {nullptr, entry.language, entry.size, nullptr, table.file, entry.offset}});
	}

	void Library::Link()
	{
		for (auto& entry : nodes)
		{
			entry.second->parent = FindNode(entry.second->parentId);
		}
		for (auto& entry : buses)
		{
			entry.second->parent = FindBus(entry.second->parentId);
		}
	}

	Node* Library::FindNode(Id id) const
	{
		return Find(nodes, id);
	}

	Bus* Library::FindBus(Id id) const
	{
		return Find(buses, id);
	}

	Bus* Library::BusOf(const Node* node) const
	{
		while (node && !node->busId)
		{
			node = node->parent;
		}
		return node ? FindBus(node->busId) : nullptr;
	}

	const Media* Library::FindMedia(const Source& source, Id language) const
	{
		const Media* best = nullptr;
		const auto range = (source.streaming ? packageMedia : bankMedia).equal_range(source.id);
		for (auto entry = range.first; entry != range.second; ++entry)
		{
			const Media& media = entry->second;
			if (media.bank && !media.bank->timesLoaded)
			{
				continue;
			}
			if (media.language == language)
			{
				return &media;
			}
			if (!media.language || !best)
			{
				best = &media;
			}
		}
		return best;
	}
} // namespace sound
