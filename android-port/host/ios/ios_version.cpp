#include "ios_version.h"
#include "art/art.h"
#include "art/packs.h"
#include "guest.h"
#include "run.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <dirent.h>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace
{
	using art::Bytes;
	using art::Fail;

	// (as Art.java has them, where the number goes up when they are made in another way)
	const char* const kVersion = ".7";
	const char* const kKept[] = {"ioshud_elements/ioshud_elements_en", "iostrack_intro/iostrack_intro_en",
		"iostrack_intro/iostrack_intro_fr", "iostrack_intro/iostrack_intro_ge", "iostrack_intro/iostrack_intro_it",
		"iostrack_intro/iostrack_intro_sp", "pausemenu/pausemenu_en", "pausemenu/pausemenu_fr",
		"pausemenu/pausemenu_ge", "pausemenu/pausemenu_it", "pausemenu/pausemenu_sp",
		"ioscommonprojects/ioscommonprojects_en", "ioscommonprojects/ioscommonprojects_fr",
		"ioscommonprojects/ioscommonprojects_ge", "ioscommonprojects/ioscommonprojects_it",
		"ioscommonprojects/ioscommonprojects_sp", "iosmainfe/iosmainfe_en"};
	const char* const kMade[] = {"touch_ios.tex", "hud_ios.bin", "intro_ios.bin", "pause_ios.bin"};

	const char* const kPackList = "/data/pack/data/common.toc"; // in the .ipa

	bool IsThere(const std::string& path)
	{
		return !access(path.c_str(), F_OK);
	}

	bool EndsWith(const std::string& text, const std::string& end)
	{
		return text.size() >= end.size() && !strcasecmp(text.c_str() + text.size() - end.size(), end.c_str());
	}

	std::string MarkOfMade(const std::string& files)
	{
		return files + "/touch_made" + kVersion;
	}

	std::string MarkOfMenu(const std::string& files)
	{
		return files + "/menu_made" + kVersion;
	}

	// An .ipa of which they couldn't be made: by its size, so that another one is tried.
	std::string MarkOfRefused(const std::string& files, const std::string& ipa)
	{
		struct stat about = {};
		stat(ipa.c_str(), &about);
		return files + "/touch_lacks" + kVersion + "." + std::to_string(about.st_size);
	}

	// ---- the .ipa, which is a .zip

	class Archive
	{
	public:
		struct Entry
		{
			std::string name;
			int method; // 0: as it is, 8: deflated
			uint32_t packedSize, size, headerAt;
		};

		explicit Archive(const std::string& path) : m_path(path) { ReadEntries(); }

		// The first whose name ends so.
		const Entry& Find(const std::string& end) const
		{
			const auto found = std::find_if(
				m_entries.begin(), m_entries.end(), [&](const Entry& entry) { return EndsWith(entry.name, end); });
			if (found == m_entries.end())
			{
				Fail("no " + end + " in " + m_path);
			}
			return *found;
		}

		// Where the entry's own bytes are.
		int64_t DataAt(const Entry& entry) const
		{
			const Bytes header = art::ReadFile(m_path, entry.headerAt, kHeader);
			if (art::ReadU32(header, 0) != 0x04034B50)
			{
				Fail("no entry where the list has one");
			}
			return int64_t(entry.headerAt) + kHeader + art::Read<uint16_t>(header, 26) +
				   art::Read<uint16_t>(header, 28);
		}

		const std::string& Path() const { return m_path; }

	private:
		static constexpr int64_t kHeader = 30, kEnd = 22, kLongestRemark = 0xFFFF;

		void ReadEntries()
		{
			struct stat about = {};
			if (stat(m_path.c_str(), &about) || about.st_size < kEnd)
			{
				Fail("can't read " + m_path);
			}
			// The end tells where the list is; a remark can follow it.
			const int64_t size = std::min<int64_t>(about.st_size, kEnd + kLongestRemark);
			const Bytes tail = art::ReadFile(m_path, about.st_size - size, size);
			int64_t end = size - kEnd;
			while (end >= 0 && art::ReadU32(tail, size_t(end)) != 0x06054B50)
			{
				--end;
			}
			if (end < 0)
			{
				Fail("not a .zip: " + m_path);
			}
			const uint32_t count = art::Read<uint16_t>(tail, size_t(end) + 10);
			const Bytes list =
				art::ReadFile(m_path, art::ReadU32(tail, size_t(end) + 16), art::ReadU32(tail, size_t(end) + 12));
			size_t at = 0;
			for (uint32_t i = 0; i < count; ++i)
			{
				if (art::ReadU32(list, at) != 0x02014B50)
				{
					Fail("the list in the .zip is broken");
				}
				const size_t nameSize = art::Read<uint16_t>(list, at + 28);
				const char* const name = reinterpret_cast<const char*>(art::At(list, at + 46, nameSize));
				m_entries.push_back({std::string(name, nameSize), art::Read<uint16_t>(list, at + 10),
					art::ReadU32(list, at + 20), art::ReadU32(list, at + 24), art::ReadU32(list, at + 42)});
				at += 46 + nameSize + art::Read<uint16_t>(list, at + 30) + art::Read<uint16_t>(list, at + 32);
			}
		}

		const std::string m_path;
		std::vector<Entry> m_entries;
	};

	// Reads an entry from its start to its end; what isn't wanted is skipped.
	class EntryReader
	{
	public:
		EntryReader(const Archive& archive, const Archive::Entry& entry)
			: m_file(fopen(archive.Path().c_str(), "rb")), m_left(entry.packedSize), m_isDeflated(entry.method == 8)
		{
			if (!m_file || fseeko(m_file.get(), archive.DataAt(entry), SEEK_SET) || (entry.method && !m_isDeflated))
			{
				Fail("can't read " + entry.name);
			}
			if (m_isDeflated && inflateInit2(&m_stream, -MAX_WBITS) != Z_OK)
			{
				Fail("no memory to unpack");
			}
		}

		~EntryReader()
		{
			if (m_isDeflated)
			{
				inflateEnd(&m_stream);
			}
		}

		EntryReader(const EntryReader&) = delete;

		// The bytes from this place on, which can't be before those that were read.
		Bytes Read(int64_t offset, size_t size)
		{
			Bytes skipped(kPiece);
			while (m_at < offset)
			{
				Take(skipped.data(), size_t(std::min<int64_t>(offset - m_at, kPiece)));
			}
			Bytes data(size);
			Take(data.data(), size);
			return data;
		}

	private:
		static constexpr size_t kPiece = 1 << 18;

		struct Close
		{
			void operator()(FILE* file) const { fclose(file); }
		};

		void Take(uint8_t* to, size_t size)
		{
			m_at += int64_t(size);
			if (!m_isDeflated)
			{
				if (fread(to, 1, size, m_file.get()) != size)
				{
					Fail("the .ipa ends too early");
				}
				return;
			}
			m_stream.next_out = to;
			m_stream.avail_out = uInt(size);
			while (m_stream.avail_out)
			{
				if (!m_stream.avail_in)
				{
					m_packed.resize(kPiece);
					const size_t count =
						fread(m_packed.data(), 1, size_t(std::min<int64_t>(m_left, kPiece)), m_file.get());
					m_left -= int64_t(count);
					m_stream.next_in = m_packed.data();
					m_stream.avail_in = uInt(count);
				}
				const int result = inflate(&m_stream, Z_NO_FLUSH);
				if ((result != Z_OK && result != Z_STREAM_END) || (result == Z_STREAM_END && m_stream.avail_out) ||
					(!m_stream.avail_in && !m_left && m_stream.avail_out))
				{
					Fail("the .ipa is damaged");
				}
			}
		}

		std::unique_ptr<FILE, Close> m_file;
		int64_t m_left; // packed, still to be read
		const bool m_isDeflated;
		int64_t m_at = 0; // unpacked, so far
		z_stream m_stream = {};
		Bytes m_packed;
	};

	// ---- the few files that are used, out of the pack "common"

	struct Wanted
	{
		std::string to;
		art::PackedFile place;
	};

	void TakeFiles(const Archive& ipa, const std::string& to)
	{
		const Archive::Entry& listEntry = ipa.Find(kPackList);
		const Bytes list = art::ReadableList(EntryReader(ipa, listEntry).Read(0, listEntry.size));
		std::vector<Wanted> wanted;
		for (const std::string name : kKept)
		{
			Wanted file = {to + name.substr(name.find('/')) + ".sip", {}};
			if (!art::FindInPack(list, "ui/felores/" + name + ".sta.sip", file.place) || file.place.part)
			{
				Fail("no " + name + " in this iOS version");
			}
			wanted.push_back(file);
		}
		// (in the order in which they come)
		std::sort(wanted.begin(), wanted.end(),
			[](const Wanted& a, const Wanted& b) { return a.place.offset < b.place.offset; });
		EntryReader pack(ipa, ipa.Find("/data/pack/data/common.M00"));
		for (const Wanted& file : wanted)
		{
			art::SaveFile(file.to, pack.Read(file.place.offset, file.place.size));
		}
	}

	// The best one that it has: the player's shortcut on the home screen gets it. None is no matter.
	void TakeIcon(const Archive& ipa, const std::string& to)
	{
		for (const char* const name : {"iTunesArtwork", "/AppIcon76x76@2x.png", "/AppIcon60x60@2x.png"})
		{
			try
			{
				const Archive::Entry& entry = ipa.Find(name);
				art::SaveFile(to, EntryReader(ipa, entry).Read(0, entry.size));
				return;
			}
			catch (const std::exception&)
			{
			}
		}
	}
} // namespace

std::string MenuPictures(const std::string& files)
{
	return files + "/menu";
}

bool HasMenuPictures(const std::string& files)
{
	return IsThere(MarkOfMenu(files));
}

bool MakeMenuPictures(const std::string& data, const std::string& files)
{
	try
	{
		mkdir(MenuPictures(files).c_str(), 0770);
		const double start = Seconds();
		art::MakeStartScreen(data, MenuPictures(files));
		art::SaveFile(MarkOfMenu(files), {});
		Log("pictures of the start screen: made in %.1f s", Seconds() - start);
		return true;
	}
	catch (const std::exception& error)
	{
		Log("no pictures for the start screen: %s", error.what());
		return false;
	}
}

// Makes pictures in a folder the first time; nothing when that doesn't work. lastMade: one of them.
static std::string MadeOnce(const std::string& folder, const char* lastMade, const std::function<void()>& make)
{
	if (IsThere(folder + "/" + lastMade))
	{
		return folder;
	}
	try
	{
		mkdir(folder.c_str(), 0770);
		make();
		return folder;
	}
	catch (const std::exception& error)
	{
		Log("no pictures of buttons: %s", error.what());
		return "";
	}
}

std::string ButtonPictures(const std::string& data, const std::string& files, bool isWindows)
{
	const std::string folder = files + (isWindows ? "/buttons_windows" : "/buttons_ios");
	return MadeOnce(folder, "wheel.png",
		[&]
		{
			isWindows ? art::MakeWindowsButtonPictures(data, folder)
					  : art::MakeIosButtonPictures(files + "/ios", folder);
		});
}

std::string TestButtonPictures(const std::string& files)
{
	const std::string folder = files + "/buttons_test";
	return HasTouchScreens(files)
			   ? MadeOnce(folder, "quit_red.png", [&] { art::MakeTestButtons(files + "/ios", folder); })
			   : "";
}

std::string IosIcon(const std::string& files)
{
	return files + "/ios/icon";
}

bool HasTouchScreens(const std::string& files)
{
	return IsThere(MarkOfMade(files)) && std::all_of(std::begin(kMade), std::end(kMade),
											 [&](const char* name) { return IsThere(files + "/" + name); });
}

std::string FindIosVersion(const std::string& documents, const std::string& files)
{
	std::string found;
	DIR* const folder = opendir(documents.c_str());
	while (const dirent* const entry = folder ? readdir(folder) : nullptr)
	{
		const std::string path = documents + "/" + entry->d_name;
		if (EndsWith(path, ".ipa") && !IsThere(MarkOfRefused(files, path)))
		{
			found = path;
		}
	}
	if (folder)
	{
		closedir(folder);
	}
	return found;
}

void KeepIosIcon(const std::string& documents, const std::string& files)
{
	if (!HasTouchScreens(files) || IsThere(IosIcon(files)))
	{
		return;
	}
	const std::string ipa = FindIosVersion(documents, files);
	try
	{
		if (!ipa.empty())
		{
			TakeIcon(Archive(ipa), IosIcon(files));
		}
	}
	catch (const std::exception& error)
	{
		Log("no icon of the iOS version: %s", error.what());
	}
}

// In a folder beside them first, so that what was there stays when this .ipa can't be used.
Taken MakeTouchScreens(const std::string& ipa, const std::string& data, const std::string& files)
{
	namespace fs = std::filesystem;
	const fs::path all = files, fresh = all / "fresh";
	std::error_code ignored;
	Taken outcome = Taken::kNotIt;
	try
	{
		fs::remove_all(fresh);
		fs::create_directories(fresh / "ios");
		const double start = Seconds();
		const Archive archive(ipa);
		archive.Find(kPackList);
		outcome = Taken::kNoButtons;
		TakeFiles(archive, fresh / "ios");
		TakeIcon(archive, fresh / "ios/icon");
		const double taken = Seconds();
		art::MakeTouchScreens(data, fresh / "ios", fresh);
		unlink(MarkOfMade(files).c_str());
		for (const char* const old : {"ios", "buttons_ios", "buttons_test"})
		{
			fs::remove_all(all / old);
		}
		fs::rename(fresh / "ios", all / "ios");
		for (const char* const name : kMade)
		{
			fs::rename(fresh / name, all / name);
		}
		art::SaveFile(MarkOfMade(files), {});
		outcome = Taken::kYes;
		Log("touch screens of the iOS version: read in %.1f s, made in %.1f s", taken - start, Seconds() - taken);
	}
	catch (const std::exception& error)
	{
		Log("no touch screens of this iOS version: %s", error.what());
	}
	fs::remove_all(fresh, ignored);
	if (outcome != Taken::kYes)
	{
		std::ofstream mark(MarkOfRefused(files, ipa));
	}
	return outcome;
}
