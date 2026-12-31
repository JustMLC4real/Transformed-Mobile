// A mod for the PC version is a handful of the game's files, changed. There a player first has to take the game's packs
// apart, and then puts the mod's files over what came out. Here the packs stay whole: a mod has a folder of its own,
// mods/<name>, with in it what would go in the game's Data folder. Each file the game asks for is looked for there first.
//
// SASRT_MODS has the names of those folders with a '/' between them; when two mods have the same file the last one's counts.
#include "Mods.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFile.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileBanks.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileHandle.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileHandleDefault.h"
#include "ATG/SumoLibraries/Sdk/SlFile/Common/SlFileSystemDefault.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

namespace
{
	typedef std::vector<SlStringT<char>> Names;

	const std::string kData = "data/"; // what the names of all files in the packs begin with

	SlFileSystem* s_mods = 0;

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

	class ModFiles : public SlFileSystem
	{
	public:
		ModFiles(SlFileDirectory* loose, const std::vector<std::string>& folders) : m_loose(loose), m_folders(folders) {}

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
			for (size_t i = m_folders.size(); i-- > 0;)
			{
				const std::string path = "mods/" + m_folders[i] + "/" + asked.substr(kData.size());
				if (SlFileSystemEntry* const file = SlFileDirectory::FindFile(SlStringT<char>(path.c_str()), m_loose))
				{
					return file;
				}
			}
			return 0;
		}

		SlFileDirectory* m_loose;
		std::vector<std::string> m_folders;
	};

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
	printf("mods: %u chosen\n", static_cast<unsigned int>(folders.size()));
}

bool IsMods(const SlFileSystem* files)
{
	return files != 0 && files == s_mods;
}
