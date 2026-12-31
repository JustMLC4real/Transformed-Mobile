#include "files/ios_version.h"
#include "files/disk.h"
#include "files/packs.h"
#include "menu/words.h"
#include "player_program.h"
#include <algorithm>
#include <filesystem>
#include <regex>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

namespace files
{
	namespace
	{
		const char* const kKept[] = {"ioshud_elements/ioshud_elements_en", "iostrack_intro/iostrack_intro_en",
			"iostrack_intro/iostrack_intro_fr", "iostrack_intro/iostrack_intro_ge", "iostrack_intro/iostrack_intro_it",
			"iostrack_intro/iostrack_intro_sp", "pausemenu/pausemenu_en", "pausemenu/pausemenu_fr", "pausemenu/pausemenu_ge",
			"pausemenu/pausemenu_it", "pausemenu/pausemenu_sp", "ioscommonprojects/ioscommonprojects_en",
			"ioscommonprojects/ioscommonprojects_fr", "ioscommonprojects/ioscommonprojects_ge",
			"ioscommonprojects/ioscommonprojects_it", "ioscommonprojects/ioscommonprojects_sp", "iosmainfe/iosmainfe_en"};
		const char* const kPack = "common";
		const char* const kIcon = "the icon"; // what it is called among the files
		constexpr int64_t kLargestIcon = 1 << 23, kLargestFile = 1 << 26;

		// The big picture for iTunes, or else the largest of the app itself.
		std::shared_ptr<SuppliedFile> FindIcon(const FileList& files)
		{
			for (const char* const pattern : {R"((.*/)?iTunesArtwork(@2x)?)", R"((.*/)?[^/]+\.app/AppIcon[^/]*\.png)"})
			{
				const std::regex isIcon(pattern);
				std::shared_ptr<SuppliedFile> best;
				for (const auto& file : files)
				{
					if (file->size < kLargestIcon && (!best || file->size > best->size) && std::regex_match(file->path, isIcon))
					{
						best = file;
					}
				}
				if (best)
				{
					return best;
				}
			}
			return nullptr;
		}

		// One of the files to keep, and where it is in the pack.
		struct Wanted
		{
			std::string to;
			art::PackedFile place;
		};

		// In the order in which they lie: a packed file can only be read from front to back.
		std::vector<Wanted> WantedInOrder(const FilesByName& files, const std::string& folder)
		{
			const art::Bytes list = ReadPackList(files, kPack);
			std::vector<Wanted> all;
			for (const std::string name : kKept)
			{
				Wanted wanted = {folder + name.substr(name.find('/')) + ".sip", {}};
				if (art::FindInPack(list, "ui/felores/" + name + ".sta.sip", wanted.place) && wanted.place.size <= kLargestFile)
				{
					all.push_back(wanted);
				}
			}
			std::sort(all.begin(), all.end(),
				[](const Wanted& a, const Wanted& b)
				{ return std::tie(a.place.part, a.place.offset) < std::tie(b.place.part, b.place.offset); });
			return all;
		}

		std::string MarkOfTaken(const std::string& appFolder)
		{
			return IosFolder(appFolder) + "/taken";
		}
	} // namespace

	FilesByName FindIosVersion(const FileList& files)
	{
		const std::string kList = "data/pack/data/common.toc";
		FilesByName found;
		const auto list = std::find_if(files.begin(), files.end(),
			[&](const std::shared_ptr<SuppliedFile>& file)
			{
				const std::string& path = file->path;
				const size_t before = path.size() - kList.size(); // (too large when the path is shorter)
				return path.size() >= kList.size() && !strcasecmp(&path[before], kList.c_str()) &&
					   (!before || path[before - 1] == '/');
			});
		if (list == files.end())
		{
			return found;
		}
		const std::string packPath = (*list)->path.substr(0, (*list)->path.size() - strlen("toc"));
		for (const auto& file : files)
		{
			if (!file->path.compare(0, packPath.size(), packPath))
			{
				found.emplace(std::string(kPack) + "." + file->path.substr(packPath.size()), file);
			}
		}
		if (const auto icon = FindIcon(files))
		{
			found.emplace(kIcon, icon);
		}
		return found;
	}

	std::string ProblemOfIosVersion(const FilesByName& files)
	{
		const std::string lacking = PackKey().empty() ? "" : LackingOf(files, kPack, "");
		return lacking.empty() ? "" : menu::Say("This iOS version is not complete: %s is missing or cut off.", {lacking});
	}

	void KeepIosVersion(const FilesByName& files, const std::string& appFolder)
	{
		const std::string folder = IosFolder(appFolder);
		unlink(MarkOfTaken(appFolder).c_str());
		for (const std::string& old : {folder, appFolder + "/buttons_ios", appFolder + "/buttons_test"})
		{
			std::filesystem::remove_all(old);
		}
		mkdir(folder.c_str(), 0770);
		if (const auto icon = files.find(kIcon); icon != files.end())
		{
			const std::string data = icon->second->ReadAll(kLargestIcon);
			art::SaveFile(IosIcon(appFolder), {data.begin(), data.end()});
		}
		std::unique_ptr<Stream> in;
		uint32_t openPart = 0;
		int64_t at = 0;
		for (const Wanted& wanted : WantedInOrder(files, folder))
		{
			if (!in || wanted.place.part != openPart)
			{
				in = files.at(PartOf(kPack, wanted.place.part))->Open();
				openPart = wanted.place.part;
				at = 0;
			}
			in->Skip(int64_t(wanted.place.offset) - at);
			art::Bytes data(wanted.place.size);
			in->ReadAll(data.data(), data.size());
			at = int64_t(wanted.place.offset) + wanted.place.size;
			art::SaveFile(wanted.to, data);
		}
		art::SaveFile(MarkOfTaken(appFolder), {});
	}

	std::string IosFolder(const std::string& appFolder)
	{
		return appFolder + "/ios";
	}

	std::string IosIcon(const std::string& appFolder)
	{
		return IosFolder(appFolder) + "/icon";
	}

	bool HasIosVersion(const std::string& appFolder)
	{
		return IsThere(MarkOfTaken(appFolder));
	}
} // namespace files
