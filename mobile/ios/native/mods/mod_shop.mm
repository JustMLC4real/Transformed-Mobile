#include "mods/mod_shop.h"
#include "files/mod_places.h"
#include "files/stream.h"
#include "menu/words.h"
#include "mods/plain_text.h"
#include "mods/record.h"
#include "mods/site.h"
#import <ImageIO/ImageIO.h>
#include <map>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <strings.h>

namespace mods
{
	namespace
	{
		const std::string kSite = "https://gamebanana.com/", kApi = kSite + "apiv11/";
		constexpr int kGame = 7138; // Sonic & All-Stars Racing Transformed
		constexpr int kOnAPage = 50, kMostPages = 20;
		constexpr size_t kMostChoices = 6; // as many as a question has room for
		constexpr size_t kLongestPage = 1 << 20, kLargestPicture = 12 << 20;
		constexpr int64_t kLargestMod = int64_t(2) << 30;
		constexpr int kNotShown = 484893; // it opens a character that costs money, without paying

		// Mods that the app does in a way of its own.
		constexpr int kRacerCount = 53801; // a program for Windows; the game itself can do this (guest/src/Mods.cpp)
		constexpr int kRacerCounts[] = {2, 3, 4, 5, 6, 8};
		constexpr int kJapanese = 749191; // what it has for Windows is only the same in another way
		// Two characters of the consoles that have one place between them, in the files of both.
		constexpr int kConsoleRacers = 753794;
		const std::pair<const char*, const char*> kConsoleRacersApart[] = {{"Xbox Avatar", "avatar"}, {"Mii", "mii"}};
		const std::map<std::string, std::string> kConsoleRacerNames = {{"beef boss", "Beef Boss (Mii)"}, {"build", "Mario (Gilius)"}};

		id ReadJson(const std::string& address)
		{
			id const read = [NSJSONSerialization JSONObjectWithData:ReadSite(kApi + address, kLongestPage) options:0 error:nil];
			if (!read)
			{
				throw std::runtime_error(address + ": no JSON");
			}
			return read;
		}

		// Adds to each what it does: that is not in the list itself.
		void Describe(NSArray<NSMutableDictionary*>* records)
		{
			if (!records.count)
			{
				return;
			}
			std::map<int, NSMutableDictionary*> byNumber;
			std::string numbers;
			for (NSMutableDictionary* const record in records)
			{
				const int number = As<NSNumber>(record[@"_idRow"]).intValue;
				byNumber[number] = record;
				numbers += (numbers.empty() ? "" : ",") + std::to_string(number);
			}
			id const texts = ReadJson("Mod/Multi?_csvRowIds=" + numbers + "&_csvProperties=_idRow,_sText");
			for (id const each in As<NSArray>(texts))
			{
				NSDictionary* const text = As<NSDictionary>(each);
				const auto found = byNumber.find(As<NSNumber>(text[@"_idRow"]).intValue);
				if (found != byNumber.end())
				{
					found->second[kInShort] = @(FirstSentence(Text(text[@"_sText"])).c_str());
				}
			}
		}

		bool IsShown(NSDictionary* record)
		{
			const bool isForAll = !As<NSNumber>(record[@"_bHasContentRatings"]).boolValue;
			NSNumber* const hasFiles = As<NSNumber>(record[@"_bHasFiles"]);
			return isForAll && (!hasFiles || hasFiles.boolValue) && As<NSNumber>(record[@"_idRow"]).intValue != kNotShown;
		}

		// "Recolors/Red + White/Data/" is called "Red + White".
		std::string NameOfVersion(const std::string& version)
		{
			std::string folder = std::regex_replace(version, std::regex("(^|/)data/$", std::regex::icase), "/");
			if (!folder.empty() && folder.back() == '/')
			{
				folder.pop_back();
			}
			return folder.substr(folder.rfind('/') + 1);
		}

		std::vector<std::string> LinesOf(NSData* data)
		{
			std::istringstream text(std::string(static_cast<const char*>(data.bytes), data.length));
			std::vector<std::string> lines;
			for (std::string line; std::getline(text, line);)
			{
				lines.push_back(line);
			}
			return lines;
		}

		std::string Small(const std::string& text)
		{
			return [@(text.c_str()) lowercaseString].UTF8String;
		}

		void AddConsoleRacersApart(Choice choice, std::vector<Choice>& choices)
		{
			for (const auto& [name, character] : kConsoleRacersApart)
			{
				choice.name = name;
				choice.character = character;
				choices.push_back(choice);
			}
		}

		// Whether it has something for Windows, beside what the game can use.
		bool AddChoices(const Mod& mod, NSDictionary* file, std::vector<Choice>& choices)
		{
			Choice choice;
			choice.size = As<NSNumber>(file[@"_nFilesize"]).longLongValue;
			choice.url = Text(file[@"_sDownloadUrl"]);
			choice.md5 = Text(file[@"_sMd5Checksum"]);
			const bool isClean = Text(file[@"_sAvResult"]) != "infected";
			const bool isTheirs = !choice.url.compare(0, kSite.size(), kSite) && choice.size < kLargestMod;
			if (!isClean || !isTheirs)
			{
				return false;
			}
			const std::string number = std::to_string(As<NSNumber>(file[@"_idRow"]).intValue);
			const std::vector<std::string> inside = LinesOf(ReadSite(kApi + "File/" + number + "/RawFileList", kLongestPage));
			if (!files::CanUseMod(inside))
			{
				return false;
			}
			const std::vector<std::string> versions = files::VersionsOfMod(inside);
			const std::string nameOfFile = std::regex_replace(Text(file[@"_sFile"]), std::regex("\\.\\w+$"), "");
			if (versions.empty() && mod.id == kConsoleRacers)
			{
				AddConsoleRacersApart(choice, choices);
			}
			else if (versions.empty())
			{
				const std::string about = Text(file[@"_sDescription"]);
				choice.name = about.empty() ? nameOfFile : about;
				choices.push_back(choice);
			}
			for (const std::string& version : versions)
			{
				choice.name = version.empty() ? nameOfFile : NameOfVersion(version);
				choice.version = version;
				if (mod.id == kConsoleRacers && Small(choice.name) == "converted")
				{
					AddConsoleRacersApart(choice, choices);
					continue;
				}
				const auto known = kConsoleRacerNames.find(Small(choice.name));
				choice.name = mod.id == kConsoleRacers && known != kConsoleRacerNames.end() ? known->second : choice.name;
				choices.push_back(choice);
			}
			return files::HasWindowsPart(inside);
		}
	} // namespace

	std::vector<ModPointer> ListOfShop()
	{
		std::vector<ModPointer> mods;
		for (int number = 1; number <= kMostPages; ++number)
		{
			NSDictionary* const page = As<NSDictionary>(ReadJson("Mod/Index?_nPerpage=" + std::to_string(kOnAPage) +
																 "&_aFilters%5BGeneric_Game%5D=" + std::to_string(kGame) +
																 "&_nPage=" + std::to_string(number)));
			NSArray* const records = As<NSArray>(page[@"_aRecords"]);
			if (!records)
			{
				throw std::runtime_error("the list has no mods");
			}
			NSMutableArray<NSMutableDictionary*>* const here = [NSMutableArray new];
			for (id const each in records)
			{
				if (IsShown(As<NSDictionary>(each)))
				{
					[here addObject:[As<NSDictionary>(each) mutableCopy]];
				}
			}
			Describe(here);
			for (NSDictionary* const record in here)
			{
				if (ModPointer mod = ModOf(record))
				{
					mods.push_back(std::move(mod));
				}
			}
			if (records.count < kOnAPage)
			{
				break;
			}
		}
		return mods;
	}

	Details DetailsInShop(const Mod& mod)
	{
		NSDictionary* const page = As<NSDictionary>(ReadJson("Mod/" + std::to_string(mod.id) + "/ProfilePage"));
		Details details;
		details.about = PlainText(Text(page[@"_sText"]));
		if (mod.id == kRacerCount)
		{
			for (const int racers : kRacerCounts)
			{
				Choice choice;
				choice.name = menu::Say("%s racers", {std::to_string(racers)});
				choice.racers = racers;
				details.choices.push_back(choice);
			}
			return details;
		}
		for (id const file in As<NSArray>(page[@"_aFiles"]))
		{
			if (details.choices.size() < kMostChoices)
			{
				details.isPartlyForWindows |= AddChoices(mod, As<NSDictionary>(file), details.choices) && mod.id != kJapanese;
			}
		}
		return details;
	}

	// Unpacked here, and no larger than a screen has use for.
	std::shared_ptr<const menu::Picture> PictureInShop(const std::string& address)
	{
		constexpr int kMostPixels = 2048;
		NSData* const data = ReadSite(address, kLargestPicture);
		const CGImageSourceRef source = CGImageSourceCreateWithData((__bridge CFDataRef)data, nullptr);
		NSDictionary* const options = @{
			(id)kCGImageSourceCreateThumbnailFromImageAlways : @YES,
			(id)kCGImageSourceCreateThumbnailWithTransform : @YES,
			(id)kCGImageSourceShouldCacheImmediately : @YES,
			(id)kCGImageSourceThumbnailMaxPixelSize : @(kMostPixels)
		};
		const CGImageRef image =
			source ? CGImageSourceCreateThumbnailAtIndex(source, 0, (__bridge CFDictionaryRef)options) : nullptr;
		if (source)
		{
			CFRelease(source);
		}
		if (!image)
		{
			throw std::runtime_error(address + ": no picture");
		}
		return std::make_shared<const menu::Picture>(image);
	}

	bool FetchFromShop(const Choice& mod, const std::string& to, const std::function<bool(int64_t)>& goOn)
	{
		int64_t fetched = 0;
		const std::string sum = FetchFile(mod.url, to,
			[&](int64_t bytes)
			{
				fetched = bytes;
				return bytes <= mod.size && goOn(bytes);
			});
		if (sum.empty() && fetched <= mod.size) // (the site gives no better sum than this one)
		{
			return false;
		}
		if (fetched != mod.size || strcasecmp(sum.c_str(), mod.md5.c_str()))
		{
			files::FailDamaged();
		}
		return true;
	}
} // namespace mods
