#include "files/mod_unpacker.h"
#include "files/disk.h"
#include "files/mod_places.h"
#include "files/supply.h"
#include "launcher/save_file.h"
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

		// Of several presets the one that ReShade's own settings name becomes the look (guest/src/scene/SlSceneLook.cpp).
		void ChooseLook(const std::string& folder)
		{
			const std::filesystem::path presets = folder + "/" + kPresetsOfMod, own = presets / "reshade.ini";
			if (!std::filesystem::is_directory(presets))
			{
				return;
			}
			std::filesystem::path used = own;
			for (const auto& entry : std::filesystem::directory_iterator(presets))
			{
				used = entry.path() != own ? entry.path() : used;
			}
			const std::string settings = ReadFile(own.string());
			const size_t line = settings.rfind("PresetPath=", 0) == 0 ? 0 : settings.find("\nPresetPath=");
			if (line != std::string::npos)
			{
				const size_t start = settings.find('=', line) + 1;
				std::string name = settings.substr(start, settings.find_first_of("\r\n", start) - start);
				name = name.substr(name.find_last_of("\\/") + 1);
				std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
				used = !name.empty() && std::filesystem::exists(presets / name) ? presets / name : used;
			}
			std::filesystem::rename(used, folder + "/look.ini");
			std::filesystem::remove_all(presets);
		}
	} // namespace

	void UnpackMod(const std::string& packed, const ModPart& part, const std::string& folder,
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
			const std::vector<std::string> places = PlacesOfModFile(file->path);
			const std::string its = VersionOfModFile(file->path);
			const bool isOfAll = std::find(versions.begin(), versions.end(), its) == versions.end();
			if (!places.empty() && (isOfAll || its == part.version) && places[0].find("/" + part.character) != std::string::npos)
			{
				wanted.push_back(file);
				size += file->size * int64_t(places.size());
			}
		}
		if (wanted.empty())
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
		const std::string save = folder + "/" + kSaveOfMod;
		if (std::filesystem::exists(save) && !SaveFile::IsGood(ReadFile(save)))
		{
			FailDamaged();
		}
		ChooseLook(folder);
	}

	void WriteRacers(const std::string& folder, int racers)
	{
		std::filesystem::create_directories(folder);
		if (!WriteFile(folder + "/racers.txt", std::to_string(racers)))
		{
			Fail("there is not enough free space on the device.");
		}
	}
} // namespace files
