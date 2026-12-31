#include "files/pc_version.h"
#include "files/disk.h"
#include "files/packs.h"
#include "menu/words.h"
#include "player_program.h"
#include <algorithm>
#include <regex>
#include <strings.h>

namespace files
{
	const char* const kFrontend = "Data/Frontend";
	const char* const kBanks = "Data/sound/SoundBanks.pck";
	const char* const kStreams = "Data/sound/StreamsMulti.pck";

	namespace
	{
		const char* const kGameData = "Data/GameData";
		const char* const kAssets = "Data/GameAssets";
		// In the pack kGameData of the version that the program is of: without it the game stops while it loads.
		const char* const kRacers = "gamedata/racers.zat";
		// In the pack kAssets. The game picks its opponents out of them, and one without files makes it stop during the race.
		const char* const kCharacters[] = {"aiai", "alexkidd", "amigo", "amy", "bdjoe", "beat", "danicapatrick", "dragon", "eggman",
			"footballmanager", "gilius", "gum", "joemusashi", "knuckles", "meemee", "metalsonic", "nights", "pudding", "reala",
			"segabot", "shadow", "shogun", "sonic", "summer", "tails", "teamfortress", "ulala", "vyse", "winter", "wreckitralph",
			"yogscast"};
		const char* const kNeeded[] = {"Data/Frontend.M00", "Data/Frontend.toc", "Data/GameAssets.M00", "Data/GameAssets.M01",
			"Data/GameAssets.toc", "Data/GameData.M00", "Data/GameData.toc", kBanks, "Data/sound/StreamsEng.pck", kStreams,
			kPlayerProgram};
		const std::string kFrontendList = "Frontend.toc";
		constexpr int64_t kLargestProgram = 1 << 26;

		bool IsEqual(const std::string& path, const std::string& other)
		{
			return !strcasecmp(path.c_str(), other.c_str());
		}

		// The folder with Frontend.toc; when there are more, the one with the shortest path. Whether there is one.
		bool FindDataFolder(const FileList& files, std::string& shortest)
		{
			bool isFound = false;
			for (const auto& file : files)
			{
				const size_t end = file->path.rfind('/') + 1; // (0 without one)
				if (IsEqual(file->path.substr(end), kFrontendList) && (!isFound || end < shortest.size()))
				{
					shortest = file->path.substr(0, end);
					isFound = true;
				}
			}
			return isFound;
		}

		// The name with its capitals where they usually are: here, unlike on Windows, they matter.
		std::string AsUsual(std::string name)
		{
			for (const char* const needed : kNeeded)
			{
				name = IsEqual(name, needed) ? needed : name;
			}
			for (const char* const folder : {"Data/sound/", "Data/movies/"})
			{
				const size_t size = strlen(folder);
				if (!strncasecmp(name.c_str(), folder, size))
				{
					name.replace(0, size, folder);
				}
			}
			return name;
		}

		bool IsRight(const std::string& pack, const art::Bytes& list)
		{
			art::PackedFile found;
			if (pack == kGameData)
			{
				return art::FindInPack(list, kRacers, found);
			}
			const auto hasCharacter = [&](const std::string& name)
			{
				return art::FindInPack(list, "characters/" + name + "/" + name + ".cpu.spc", found);
			};
			return pack != kAssets || std::all_of(std::begin(kCharacters), std::end(kCharacters), hasCharacter);
		}
	} // namespace

	const char* const kPcPacks[3] = {kFrontend, kAssets, kGameData};

	FilesByName FindPcVersion(const FileList& files)
	{
		static const std::regex s_wanted(
			R"(Data/\w+\.(M\d\d|toc)|Data/sound/(SoundBanks|Streams\w+)\.pck|Data/movies/\w+\.usm)", std::regex::icase);
		FilesByName found;
		std::string dataFolder;
		if (!FindDataFolder(files, dataFolder))
		{
			return found;
		}
		const size_t above = dataFolder.size() < 2 ? std::string::npos : dataFolder.rfind('/', dataFolder.size() - 2);
		const std::string programPath = dataFolder.substr(0, above + 1) + kPlayerProgram; // (npos + 1 is 0)
		for (const auto& file : files)
		{
			if (IsEqual(file->path, programPath))
			{
				found.emplace(kPlayerProgram, file);
			}
			else if (!file->path.compare(0, dataFolder.size(), dataFolder))
			{
				const std::string name = "Data/" + file->path.substr(dataFolder.size());
				if (std::regex_match(name, s_wanted))
				{
					found.emplace(AsUsual(name), file);
				}
			}
		}
		return found;
	}

	std::string ProblemOfPcVersion(const FilesByName& files, const std::string& folder)
	{
		for (const char* const name : kNeeded)
		{
			const auto file = files.find(name);
			if (file == files.end() ? SizeOf(folder + "/" + name) < 0 : !file->second->size)
			{
				return IsCutOff(name);
			}
		}
		const auto program = files.find(kPlayerProgram);
		if (program != files.end())
		{
			if (program->second->IsInOrder())
			{
				return ""; // (to look into an archive's files all of it has to be unpacked: FileCopier sees to that)
			}
			if (!FitsGame(program->second->ReadAll(kLargestProgram))) // (first, as the lists can't be read without it)
			{
				return IsOther(kPlayerProgram);
			}
		}
		for (const char* const pack : kPcPacks)
		{
			if (!files.count(ListOf(pack)))
			{
				continue; // (it was copied before)
			}
			const std::string lacking = LackingOf(files, pack, folder);
			if (!lacking.empty())
			{
				return IsCutOff(lacking);
			}
			if (!IsRight(pack, ReadPackList(files, pack)))
			{
				return IsOther(ListOf(pack));
			}
		}
		return "";
	}

	std::string MissingIn(const std::string& folder)
	{
		const auto missing = std::find_if(
			std::begin(kNeeded), std::end(kNeeded), [&](const char* name) { return SizeOf(folder + "/" + name) < 0; });
		return missing == std::end(kNeeded) ? "" : *missing;
	}

	std::string CutOffIn(const std::string& folder)
	{
		for (const char* const pack : kPcPacks)
		{
			std::vector<int64_t> sizes;
			try
			{
				sizes = art::PartSizes(ReadPackList(folder + "/" + ListOf(pack)));
			}
			catch (const std::exception&)
			{
				return ListOf(pack);
			}
			for (size_t i = 0; i < sizes.size(); ++i)
			{
				if (sizes[i] > 0 && SizeOf(folder + "/" + PartOf(pack, i)) < sizes[i])
				{
					return PartOf(pack, i);
				}
			}
		}
		return "";
	}

	bool IsRightList(const std::string& pack, const std::string& path)
	{
		return IsRight(pack, ReadPackList(path));
	}

	std::string IsCutOff(const std::string& name)
	{
		return menu::Say("This PC version is not complete: %s is missing or cut off.", {name});
	}

	std::string IsOther(const std::string& name)
	{
		return menu::Say(
			"%s is another one than the app needs. Let Steam verify the files of the game, and choose it again.", {name});
	}
} // namespace files
