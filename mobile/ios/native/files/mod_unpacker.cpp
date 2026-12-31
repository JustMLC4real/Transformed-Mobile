#include "files/mod_unpacker.h"
#include "files/disk.h"
#include "files/mod_places.h"
#include "files/supply.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace files
{
	namespace
	{
		constexpr int64_t kSpaceToLeave = 200 << 20;

		// How many bytes it wrote.
		int64_t Unpack(const SuppliedFile& file, const std::string& folder)
		{
			std::vector<std::shared_ptr<FILE>> copies;
			for (const std::string& place : PlacesOfModFile(file.path))
			{
				const std::filesystem::path copy = folder + "/" + place;
				std::filesystem::create_directories(copy.parent_path());
				copies.emplace_back(fopen(copy.c_str(), "wb"), [](FILE* open) { open ? fclose(open) : 0; });
			}
			const std::unique_ptr<Stream> from = file.Open();
			std::vector<char> block(1 << 18);
			int64_t size = 0;
			while (const size_t count = from->Read(block.data(), block.size()))
			{
				for (const auto& copy : copies)
				{
					if (!copy || fwrite(block.data(), 1, count, copy.get()) != count)
					{
						Fail("there is not enough free space on the device.");
					}
					size += int64_t(count);
				}
			}
			for (const auto& copy : copies)
			{
				if (!copy || fflush(copy.get()))
				{
					Fail("there is not enough free space on the device.");
				}
			}
			if (size != file.size * int64_t(copies.size()))
			{
				FailDamaged();
			}
			return size;
		}
	} // namespace

	void UnpackMod(const std::string& packed, const std::string& version, const std::string& folder,
		const std::function<void(int64_t, int64_t)>& progress)
	{
		const FileList files = FilesInPacked(packed);
		std::vector<std::string> names;
		for (const auto& file : files)
		{
			names.push_back(file->path);
		}
		const std::vector<std::string> versions = VersionsOfMod(names);
		FileList wanted;
		int64_t size = 0;
		for (const auto& file : files)
		{
			const size_t places = PlacesOfModFile(file->path).size();
			const std::string its = VersionOfModFile(file->path);
			const bool isOfAll = std::find(versions.begin(), versions.end(), its) == versions.end();
			if (places && (isOfAll || its == version))
			{
				wanted.push_back(file);
				size += file->size * int64_t(places);
			}
		}
		if (wanted.empty() || !CanUseMod(names))
		{
			Fail("there is nothing in it for the game");
		}
		std::filesystem::create_directories(folder);
		if (FreeSpace(folder) < size + kSpaceToLeave)
		{
			Fail("there is not enough free space on the device.");
		}
		int64_t done = 0;
		for (const auto& file : wanted)
		{
			done += Unpack(*file, folder);
			progress(done, size);
		}
	}
} // namespace files
