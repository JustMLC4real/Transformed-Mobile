#include "files/packs.h"
#include "files/disk.h"
#include "player_program.h"
#include <cstdio>
#include <exception>

namespace files
{
	namespace
	{
		constexpr int64_t kLargestList = 1 << 24;
	}

	std::string ListOf(const std::string& pack)
	{
		return pack + ".toc";
	}

	std::string PartOf(const std::string& pack, size_t number)
	{
		char end[16];
		snprintf(end, sizeof end, ".M%02zu", number);
		return pack + end;
	}

	art::Bytes ReadPackList(const FilesByName& files, const std::string& pack)
	{
		const std::string data = files.at(ListOf(pack))->ReadAll(kLargestList);
		return art::ReadableList({data.begin(), data.end()}, PackKey());
	}

	art::Bytes ReadPackList(const std::string& path)
	{
		return art::ReadableList(art::ReadFile(path), PackKey());
	}

	std::string LackingOf(const FilesByName& files, const std::string& pack, const std::string& folder)
	{
		std::vector<int64_t> sizes;
		try
		{
			sizes = art::PartSizes(ReadPackList(files, pack));
		}
		catch (const std::exception&)
		{
			return ListOf(pack);
		}
		for (size_t i = 0; i < sizes.size(); ++i)
		{
			const std::string name = PartOf(pack, i);
			const auto part = files.find(name);
			const bool isThere = part != files.end() ? part->second->size >= sizes[i]
													 : !folder.empty() && SizeOf(folder + "/" + name) >= sizes[i];
			if (sizes[i] > 0 && !isThere)
			{
				return name;
			}
		}
		return "";
	}
} // namespace files
