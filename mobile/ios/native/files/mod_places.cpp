#include "files/mod_places.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>

namespace files
{
	namespace
	{
		// The folders that the PC version's packs have, and the two beside them.
		const std::set<std::string> kFolders = {"characters", "config", "fecharacters", "frontend", "gamedata", "gamemodes",
			"genericfx", "levels", "localcharacters", "movies", "sound", "ui", "weapons"};
		const char* const kForWindows[] = {".exe", ".dll", ".asi", ".bat", ".ps1"};

		bool EndsWith(const std::string& text, const std::string& end)
		{
			return text.size() >= end.size() && !text.compare(text.size() - end.size(), end.size(), end);
		}

		std::string Small(std::string text)
		{
			std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
			return text;
		}

		// Without spaces around it, and with the slashes one way.
		std::string Tidy(const std::string& path)
		{
			const size_t first = path.find_first_not_of(" \t\r\n"), last = path.find_last_not_of(" \t\r\n");
			std::string name = first == std::string::npos ? "" : path.substr(first, last - first + 1);
			std::replace(name.begin(), name.end(), '\\', '/');
			return name;
		}

		std::vector<std::string> PartsOf(const std::string& path)
		{
			std::vector<std::string> parts = {""};
			for (const char letter : path)
			{
				if (letter == '/')
				{
					parts.emplace_back();
				}
				else
				{
					parts.back() += letter;
				}
			}
			while (parts.size() > 1 && parts.back().empty()) // (of a folder)
			{
				parts.pop_back();
			}
			return parts;
		}

		// movies/a.usm or sound/b.pck, and nothing else that is in those folders.
		bool IsForNothing(const std::string& place)
		{
			const size_t slash = place.find('/');
			const std::string folder = place.substr(0, slash), file = place.substr(slash + 1);
			const bool isMovie = folder == "movies", isSound = folder == "sound";
			return (isMovie || isSound) && (file.find('/') != std::string::npos || file.size() < 5 || !EndsWith(file, isMovie ? ".usm" : ".pck"));
		}

		// Settings of ReShade, which most makers of a look for the game use.
		bool IsPreset(const std::string& file)
		{
			return file == "reshade.ini" || (EndsWith(file, ".ini") && file.find("preset") != std::string::npos);
		}

		// A character in a folder of its own, without the folder that this belongs in: name/name.cpu.spc.
		std::string CharacterFileOf(const std::vector<std::string>& parts)
		{
			if (parts.size() < 2)
			{
				return "";
			}
			const std::string &folder = parts[parts.size() - 2], &file = parts.back();
			const bool isName = !folder.empty() && std::all_of(folder.begin(), folder.end(),
													   [](char c) { return isalnum(uint8_t(c)) || c == '_'; });
			return isName && (file == folder + ".cpu.spc" || file == folder + ".gpu.spc") ? folder + "/" + file : "";
		}
	} // namespace

	const std::string kSaveOfMod = "save/ast_save.bin", kPresetsOfMod = "look/";

	bool CanUseMod(const std::vector<std::string>& paths)
	{
		return std::any_of(paths.begin(), paths.end(), [](const std::string& path) { return !PlacesOfModFile(path).empty(); });
	}

	bool HasWindowsPart(const std::vector<std::string>& paths)
	{
		return std::any_of(paths.begin(), paths.end(),
			[](const std::string& path)
			{
				const std::string name = Small(Tidy(path));
				return std::any_of(
					std::begin(kForWindows), std::end(kForWindows), [&](const char* end) { return EndsWith(name, end); });
			});
	}

	std::vector<std::string> PlacesOfModFile(const std::string& path)
	{
		const std::vector<std::string> parts = PartsOf(Small(Tidy(path)));
		if (std::find(parts.begin(), parts.end(), "..") != parts.end())
		{
			return {};
		}
		if (parts.back() == "ast_save.bin")
		{
			return {kSaveOfMod};
		}
		for (size_t i = 0; i + 1 < parts.size(); ++i)
		{
			if (kFolders.count(parts[i]))
			{
				std::string place = parts[i];
				for (size_t next = i + 1; next < parts.size(); ++next)
				{
					place += "/" + parts[next];
				}
				return IsForNothing(place) ? std::vector<std::string>{} : std::vector<std::string>{place};
			}
		}
		if (IsPreset(parts.back()))
		{
			return {kPresetsOfMod + parts.back()};
		}
		const std::string character = CharacterFileOf(parts);
		if (character.empty())
		{
			return {};
		}
		const bool isInMenu = character.find("_fe/") != std::string::npos;
		return isInMenu ? std::vector<std::string>{"fecharacters/" + character}
						: std::vector<std::string>{"characters/" + character, "localcharacters/" + character};
	}

	std::string VersionOfModFile(const std::string& path)
	{
		const std::string name = Tidy(path);
		const std::vector<std::string> parts = PartsOf(name);
		size_t start = 0;
		for (size_t i = 0; i + 1 < parts.size(); ++i)
		{
			if (kFolders.count(Small(parts[i])))
			{
				return name.substr(0, start);
			}
			start += parts[i].size() + 1;
		}
		return "";
	}

	std::vector<std::string> VersionsOfMod(const std::vector<std::string>& paths)
	{
		std::map<std::string, std::set<std::string>> versionsOfPlace;
		std::set<std::string> versions;
		for (const std::string& path : paths)
		{
			for (const std::string& place : PlacesOfModFile(path))
			{
				versionsOfPlace[place].insert(VersionOfModFile(path));
				versions.insert(VersionOfModFile(path));
			}
		}
		std::set<std::string> rivals;
		for (const auto& [place, found] : versionsOfPlace)
		{
			if (found.size() > 1)
			{
				rivals.insert(found.begin(), found.end());
			}
		}
		if (rivals.empty())
		{
			return {};
		}
		if (!rivals.count("")) // (what is in no folder goes with each of them)
		{
			versions.erase("");
		}
		return {versions.begin(), versions.end()};
	}
} // namespace files
