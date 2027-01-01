// A mod for the PC version is a handful of the game's files, changed. There a player first has to take the game's packs
// apart, and then puts the mod's files over what came out. Here the packs stay whole: a mod has a folder of its own,
// mods/<name>, with in it what would go in the game's Data folder. Each file the game asks for is looked for there first.
//
// SASRT_MODS has the names of those folders with a '/' between them; when two mods have the same file the last one's counts.
// Movies and sound (movies/, sound/) are read by the host: host/windows/mods.cpp.
//
// Some mods are more than files. "Japanese Port" brings the texts and the speech of the PlayStation 3 version, under names
// that the PC version never asks for; its own library for Windows makes the game do so. Here it is enough to give them
// when the game asks for those of the player's language. Another sets how many race: a number in racers.txt, that the
// app wrote. And one has models of the Xbox avatar or of a Mii, whom the PC version knows but does not show.
#include "Mods.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFile.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileBanks.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileHandle.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileHandleDefault.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileSystemDefault.h"
#include "Libraries/Race/Source/GameConfig.h"
#include "Libraries/Race/Source/GameDatabase.h"
#include "Libraries/SeSumoTool/SumoTool/Hash.h"
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace
{
	typedef std::vector<SlStringT<char>> Names;

	const std::string kData = "data/"; // what the names of all files in the packs begin with

	const char* const kJapaneseSpeech = "sound/streamsjpn.pck";
	const char* const kRacers = "racers.txt";
	const int kMostRacers = 10;

	class ModFiles;

	ModFiles* s_mods = 0;
	int s_racers = 0; // 0: as many as in the game itself

	std::string AsWritten(const SlStringT<char>& name)
	{
		std::string text = name.AsChar() != 0 ? name.AsChar() : "";
		for (char& letter : text)
		{
			letter = letter == '\\' ? '/' : letter >= 'A' && letter <= 'Z' ? letter + ('a' - 'A') : letter;
		}
		return text;
	}

	// A file of a mod. The game knows what it loaded by the name in the handle, so that stays the one it asked for.
	class ModFile : public SlFileHandleDefault
	{
	public:
		ModFile(const SlStringT<char>& asked, SlFileSystemEntry* file)
			: SlFileHandleDefault(file->GetPathAndFilename(), file), m_asked(asked)
		{
		}

		const SlStringT<char>& GetPathAndFilename() const override { return m_asked; }

	private:
		SlStringT<char> m_asked;
	};

	// The Japanese file for a file of the menus' texts in another language ("..._en.stz"), or for the weapons: there one of
	// them is another thing in Japan. Empty for all others.
	std::string InJapanese(const std::string& name)
	{
		static const char* const s_languages[] = {"_en.stz", "_us.stz", "_fr.stz", "_ge.stz", "_it.stz", "_sp.stz"};
		for (const char* const language : s_languages)
		{
			const size_t length = strlen(language);
			if (name.size() > length && name.compare(name.size() - length, length, language) == 0)
			{
				return name.substr(0, name.size() - length) + "_jp.stz";
			}
		}
		const std::string weapons = "weapons/weapons.";
		return name.compare(0, weapons.size(), weapons) == 0 ? "weapons/puyo_jp." + name.substr(weapons.size()) : "";
	}

	class ModFiles : public SlFileSystem
	{
	public:
		ModFiles(SlFileDirectory* loose, const std::vector<std::string>& folders) : m_loose(loose), m_folders(folders)
		{
			m_isJapanese = FindInFolders(kJapaneseSpeech) != 0;
		}

		const char* GetName() const override { return "Mods"; }

		bool CanRemoveWithHandlesLive() const override { return true; }

		SlFileHandle* CreateFileHandle(const SlStringT<char>& name, unsigned int flags) override
		{
			const unsigned int kWriting = SlFileHandle::kFlag_Write | SlFileHandle::kFlag_Create | SlFileHandle::kFlag_CreateNew;
			SlFileSystemEntry* const file = (flags & kWriting) == 0 ? Find(name) : 0;
			if (file == 0)
			{
				return 0;
			}
			printf("mods: %s\n", file->GetPathAndFilename().AsChar());
			return new ModFile(name, file);
		}

		bool DoesFileExist(const SlStringT<char>& name) const override { return Find(name) != 0; }

		bool GetFileSize(unsigned int& size, const SlStringT<char>& name) const override
		{
			const SlFileSystemEntry* const file = Find(name);
			size = file != 0 ? file->GetSize() : 0;
			return file != 0;
		}

		bool Has(const std::string& name) const { return FindInFolders(name) != 0; }

		std::string PathOf(const std::string& name) const
		{
			SlFileSystemEntry* const file = FindInFolders(name);
			return file != 0 ? file->GetPathAndFilename().AsChar() : "";
		}

		// (a folder that only a mod has: the game lists none of those)
		bool DoesDirectoryExist(const SlStringT<char>&) const override { return false; }
		void GetDirectoryNamesInDirectory(Names*, const SlStringT<char>&) const override {}
		void GetFileNamesInDirectory(Names*, const SlStringT<char>&) const override {}

	private:
		SlFileSystemEntry* Find(const SlStringT<char>& name) const
		{
			const std::string asked = AsWritten(name);
			if (asked.compare(0, kData.size(), kData) != 0)
			{
				return 0;
			}
			const std::string wanted = asked.substr(kData.size());
			const std::string inJapanese = m_isJapanese ? InJapanese(wanted) : "";
			SlFileSystemEntry* const japanese = inJapanese.empty() ? 0 : FindInFolders(inJapanese);
			return japanese != 0 ? japanese : FindInFolders(wanted);
		}

		SlFileSystemEntry* FindInFolders(const std::string& name) const
		{
			for (size_t i = m_folders.size(); i-- > 0;)
			{
				const std::string path = "mods/" + m_folders[i] + "/" + name;
				if (SlFileSystemEntry* const file = SlFileDirectory::FindFile(SlStringT<char>(path.c_str()), m_loose))
				{
					return file;
				}
			}
			return 0;
		}

		SlFileDirectory* m_loose;
		std::vector<std::string> m_folders;
		bool m_isJapanese;
	};

	// How many race, when a mod says so.
	int RacersOfMods(const std::vector<std::string>& folders)
	{
		int racers = 0;
		for (const std::string& folder : folders)
		{
			if (FILE* const file = fopen(("mods/" + folder + "/" + kRacers).c_str(), "r"))
			{
				char text[8] = {};
				fgets(text, sizeof(text), file);
				fclose(file);
				const int number = atoi(text);
				racers = number > 0 ? std::min(number, kMostRacers) : racers;
			}
		}
		return racers;
	}

	std::vector<std::string> ChosenFolders()
	{
		const char* const chosen = getenv("SASRT_MODS");
		std::vector<std::string> folders;
		std::string folder;
		for (const char* at = chosen != 0 ? chosen : ""; ; ++at)
		{
			if (*at != 0 && *at != '/')
			{
				folder += *at;
				continue;
			}
			if (!folder.empty())
			{
				folders.push_back(folder);
				folder.clear();
			}
			if (*at == 0)
			{
				return folders;
			}
		}
	}
} // namespace

void AddMods(SlFileSystemDefault* loose)
{
	const std::vector<std::string> folders = ChosenFolders();
	if (folders.empty())
	{
		return;
	}
	s_mods = new ModFiles(loose->m_pCache, folders);
	SlFile_AddFileSystem(1, s_mods);
	SlFile_SetFileSystemEnabledByName(1, s_mods->GetName(), true);
	s_racers = RacersOfMods(folders);
	printf("mods: %u chosen, %d racers\n", static_cast<unsigned int>(folders.size()), s_racers);
}

void SetRacerCountOfMods(EventInfo& event)
{
	const bool isRace = strcmp(event.m_pName, "SingleRace") == 0 || strcmp(event.m_pName, "BattleRace") == 0 ||
						strcmp(event.m_pName, "BoostRace") == 0;
	if (s_racers != 0 && isRace)
	{
		event.m_maxRacers = s_racers;
		event.m_maxAIRacers = s_racers;
	}
}

void OpenRacerOfMods()
{
	// The select screen has room for one more than there are: the avatar goes first, as the mod's Mii may have no driver.
	for (const char* const name : {"avatar", "mii"})
	{
		const std::string model = std::string("characters/") + name + "/" + name + ".cpu.spc";
		RacerInfo* const racer = s_mods != 0 && s_mods->Has(model) ? GameDatabase::GetRacer(Hash(name)) : 0;
		if (racer != 0)
		{
			racer->m_availableInFrontEnd = true;
			racer->m_availableOnPc = true;
			racer->m_unlocked = true;
			return;
		}
	}
}

std::string PathOfModFile(const char* name)
{
	return s_mods != 0 ? s_mods->PathOf(name) : "";
}

bool IsMods(const SlFileSystem* files)
{
	return files != 0 && files == static_cast<const SlFileSystem*>(s_mods);
}
