#include "mods/mod_library.h"
#include "files/mod_places.h"
#include "mods/record.h"
#include <algorithm>
#include <filesystem>
#include <set>
#include <sstream>

namespace mods
{
	namespace
	{
		const char* const kList = "/mods.json";

		std::string NameOfFolder(const Mod& mod)
		{
			return "gb" + std::to_string(mod.id);
		}

		std::set<std::string> FilesIn(const std::string& folder)
		{
			std::set<std::string> files;
			std::error_code error;
			for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, error))
			{
				if (entry.is_regular_file(error))
				{
					files.insert(entry.path().string().substr(folder.size()));
				}
			}
			return files;
		}
	} // namespace

	std::string FolderWithSave(const std::string& gameFolder, const std::string& folders)
	{
		std::istringstream names(folders);
		std::string with;
		for (std::string name; std::getline(names, name, '/');)
		{
			std::error_code error;
			with = std::filesystem::exists(gameFolder + "/mods/" + name + "/" + files::kSaveOfMod, error) ? name : with;
		}
		return with;
	}

	std::string SaveFolderOf(const std::string& ownFiles, const std::string& folder)
	{
		return ownFiles + "/save_" + folder;
	}

	ModLibrary::ModLibrary(const std::string& gameFolder, const std::string& ownFiles)
		: m_folder(gameFolder + "/mods"), m_ownFiles(ownFiles)
	{
		NSData* const json = [NSData dataWithContentsOfFile:@((m_folder + kList).c_str())];
		id const list = json ? [NSJSONSerialization JSONObjectWithData:json options:0 error:nil] : nil;
		for (id const each in As<NSArray>(list))
		{
			NSDictionary* const kept = As<NSDictionary>(each);
			ModPointer mod = ModOf(As<NSDictionary>(kept[@"mod"]));
			std::error_code error;
			if (mod && std::filesystem::is_directory(FolderOf(*mod), error))
			{
				m_mods.push_back({std::move(mod), bool(As<NSNumber>(kept[@"on"]).boolValue)});
			}
		}
	}

	void ModLibrary::Save() const
	{
		NSMutableArray* const list = [NSMutableArray new];
		for (const Kept& kept : m_mods)
		{
			NSData* const json = [NSData dataWithBytes:kept.mod->record.data() length:kept.mod->record.size()];
			[list addObject:@{@"mod" : [NSJSONSerialization JSONObjectWithData:json options:0 error:nil], @"on" : @(kept.isOn)}];
		}
		std::error_code error;
		std::filesystem::create_directories(m_folder, error);
		NSData* const json = [NSJSONSerialization dataWithJSONObject:list options:0 error:nil];
		if (![json writeToFile:@((m_folder + kList).c_str()) atomically:YES])
		{
			Log("the list of mods can't be kept");
		}
	}

	size_t ModLibrary::Find(const Mod& mod) const
	{
		size_t at = 0;
		while (at < m_mods.size() && m_mods[at].mod->id != mod.id)
		{
			++at;
		}
		return at;
	}

	std::string ModLibrary::FolderOf(const Mod& mod) const
	{
		return m_folder + "/" + NameOfFolder(mod);
	}

	std::vector<ModPointer> ModLibrary::All() const
	{
		std::vector<ModPointer> all;
		for (auto kept = m_mods.rbegin(); kept != m_mods.rend(); ++kept)
		{
			all.push_back(kept->mod);
		}
		return all;
	}

	bool ModLibrary::IsOn(const Mod& mod) const
	{
		const size_t at = Find(mod);
		return at < m_mods.size() && m_mods[at].isOn;
	}

	bool ModLibrary::HasSave(const Mod& mod) const
	{
		std::error_code error;
		return std::filesystem::exists(FolderOf(mod) + "/" + files::kSaveOfMod, error);
	}

	void ModLibrary::Add(ModPointer mod)
	{
		if (Has(*mod))
		{
			m_mods.erase(m_mods.begin() + ptrdiff_t(Find(*mod)));
		}
		m_mods.push_back({std::move(mod), true});
		Save();
	}

	void ModLibrary::Turn(const Mod& mod, bool on)
	{
		const size_t at = Find(mod);
		m_mods[at].isOn = on;
		if (on)
		{
			std::rotate(m_mods.begin() + ptrdiff_t(at), m_mods.begin() + ptrdiff_t(at) + 1, m_mods.end());
		}
		Save();
	}

	void ModLibrary::Delete(const Mod& mod)
	{
		const std::string folder = FolderOf(mod);
		m_mods.erase(m_mods.begin() + ptrdiff_t(Find(mod)));
		Save();
		std::error_code error;
		std::filesystem::remove_all(folder, error);
		std::filesystem::remove_all(SaveFolderOf(m_ownFiles, NameOfFolder(mod)), error);
	}

	ModPointer ModLibrary::RivalOf(const Mod& mod) const
	{
		const std::set<std::string> own = FilesIn(FolderOf(mod));
		for (const Kept& each : m_mods)
		{
			if (!each.isOn || each.mod->id == mod.id)
			{
				continue;
			}
			for (const std::string& file : FilesIn(FolderOf(*each.mod)))
			{
				if (own.count(file))
				{
					return each.mod;
				}
			}
		}
		return nullptr;
	}

	std::string ModLibrary::Environment() const
	{
		std::string folders;
		for (const Kept& each : m_mods)
		{
			if (each.isOn)
			{
				folders += (folders.empty() ? " SASRT_MODS=" : "/") + NameOfFolder(*each.mod);
			}
		}
		return folders;
	}
} // namespace mods
