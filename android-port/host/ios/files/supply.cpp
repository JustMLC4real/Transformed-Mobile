#include "files/supply.h"
#include "files/archive_reader.h"
#include "files/zip_reader.h"
#include "menu/words.h"
#include <algorithm>
#include <cstdlib>
#include <dirent.h>
#include <exception>
#include <regex>
#include <sys/stat.h>
#include <unistd.h>

namespace files
{
	namespace
	{
		constexpr int kDeepestFolder = 9;
		constexpr size_t kMostFiles = 30000;
		constexpr int64_t kSmallestInner = 1 << 20; // smaller packed files are not looked into: the game isn't in those

		bool Matches(const std::string& path, const char* pattern)
		{
			return std::regex_match(path, std::regex(pattern, std::regex::icase));
		}

		class FileInFolder : public SuppliedFile
		{
		public:
			FileInFolder(const std::string& path, int64_t size, const std::string& place) : SuppliedFile(path, size)
			{
				document = {place};
			}

			std::unique_ptr<Stream> Open() const override { return Zone::Of(document.path).Open(); }

			std::optional<Zone> Where() const override { return Zone::Of(document.path); }
		};

		void AddFolder(FileList& files, const std::string& place, const std::string& path, int depth)
		{
			DIR* const folder = depth <= kDeepestFolder && files.size() <= kMostFiles ? opendir(place.c_str()) : nullptr;
			std::vector<std::string> folders;
			while (const dirent* const entry = folder ? readdir(folder) : nullptr)
			{
				const std::string name = entry->d_name, inside = place + "/" + name;
				struct stat about = {};
				if (name == "." || name == ".." || stat(inside.c_str(), &about))
				{
					continue;
				}
				if (S_ISDIR(about.st_mode))
				{
					folders.push_back(name);
				}
				else
				{
					files.push_back(std::make_shared<FileInFolder>(path + name, about.st_size, inside));
				}
			}
			if (folder)
			{
				closedir(folder);
			}
			for (const std::string& name : folders)
			{
				AddFolder(files, place + "/" + name, path + name + "/", depth + 1);
			}
		}

		// A copy that has no name any more, so it goes when nobody reads it: of what is packed twice.
		Zone CopyOf(Stream& from)
		{
			const char* const folder = getenv("TMPDIR");
			std::string path = std::string(folder ? folder : "/tmp") + "/chosen.XXXXXX";
			const int to = mkstemp(path.data());
			if (to < 0)
			{
				Fail("there is not enough free space on the device.");
			}
			const Zone copy = Zone::Of(path);
			unlink(path.c_str());
			const std::unique_ptr<const int, void (*)(const int*)> closes(&to, [](const int* file) { close(*file); });
			std::vector<char> block(1 << 20);
			while (const size_t count = from.Read(block.data(), block.size()))
			{
				if (write(to, block.data(), count) != ssize_t(count))
				{
					Fail("there is not enough free space on the device.");
				}
			}
			return {copy.file, 0, copy.file->Size()};
		}

		FileList FilesInZone(const Zone& zone, const std::string& pathBefore, const Document& document)
		{
			std::optional<FileList> files = IsZip(zone) ? ListZip(zone, pathBefore) : std::nullopt;
			if (!files) // (this wants a file of its own)
			{
				files = ListArchive(zone.start ? CopyOf(*zone.Open()).file : zone.file, pathBefore);
			}
			for (const auto& file : *files)
			{
				file->document = document;
				file->isPacked = true;
			}
			return *files;
		}
	} // namespace

	FileList FilesInFolder(const std::string& folder)
	{
		FileList files;
		AddFolder(files, folder, "", 0);
		return files;
	}

	FileList FilesInPacked(const std::string& path)
	{
		if (Matches(path, R"(.*(\.part\d+\.rar|\.r\d\d|\.z\d\d|\.\d\d\d))"))
		{
			Fail("something packed in parts has to be unpacked first");
		}
		return FilesInZone(Zone::Of(path), "", {path});
	}

	FileList FilesInInner(const FileList& files)
	{
		FileList found;
		std::exception_ptr problem;
		for (const auto& file : files)
		{
			if (file->size < kSmallestInner || !Matches(file->path, R"(.*\.(ipa|zip|rar|7z|tar|tgz|txz|tar\.gz|tar\.xz))"))
			{
				continue;
			}
			try
			{
				const std::optional<Zone> zone = file->Where();
				const FileList inside = FilesInZone(zone ? *zone : CopyOf(*file->Open()), file->path + "/", file->document);
				found.insert(found.end(), inside.begin(), inside.end());
			}
			catch (const std::exception&)
			{
				problem = std::current_exception();
			}
		}
		if (problem && found.empty())
		{
			std::rethrow_exception(problem);
		}
		return found;
	}
} // namespace files
