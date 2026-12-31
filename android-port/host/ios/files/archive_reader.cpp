#include "files/archive_reader.h"
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <unistd.h>

namespace files
{
	namespace
	{
		class Archive
		{
		public:
			explicit Archive(std::shared_ptr<const OpenFile> file) : m_file(std::move(file)) { Begin(); }

			~Archive() { archive_read_free(m_packed); }

			Archive(const Archive&) = delete;

			// On to the next file; whether there is one.
			bool Next()
			{
				++m_reader;
				const int result = archive_read_next_header(m_packed, &m_entry);
				if (result == ARCHIVE_EOF)
				{
					return false;
				}
				if (result < ARCHIVE_WARN ? archive_read_has_encrypted_entries(m_packed) > 0 : archive_entry_is_encrypted(m_entry))
				{
					Fail("the file has a password");
				}
				if (result < ARCHIVE_WARN)
				{
					Fail(m_number < 0 ? "this kind of file cannot be opened" : "the file is damaged");
				}
				++m_number;
				return true;
			}

			int Number() const { return m_number; } // of the file that it is at

			std::string Name() const
			{
				const char* const utf8 = archive_entry_pathname_utf8(m_entry);
				const char* const letters = utf8 ? utf8 : archive_entry_pathname(m_entry);
				std::string name = letters ? letters : "";
				std::replace(name.begin(), name.end(), '\\', '/');
				while (name.compare(0, 2, "./") == 0)
				{
					name.erase(0, 2);
				}
				return name;
			}

			// Below 0 when it is not a file but a folder or the like.
			int64_t Size() const { return archive_entry_filetype(m_entry) == AE_IFREG ? archive_entry_size(m_entry) : -1; }

			// Goes to the file with this number; tells who reads it now.
			int GoTo(int number)
			{
				if (m_number >= number)
				{
					Begin();
				}
				while (m_number < number)
				{
					if (!Next())
					{
						FailDamaged();
					}
				}
				return ++m_reader;
			}

			size_t Read(int reader, void* to, size_t size)
			{
				const la_ssize_t came = reader == m_reader ? archive_read_data(m_packed, to, size) : -1; // (read out of order)
				if (came < 0)
				{
					FailDamaged();
				}
				return size_t(came);
			}

		private:
			void Begin()
			{
				archive_read_free(m_packed);
				m_packed = archive_read_new();
				m_number = -1;
				for (const auto allow : {archive_read_support_filter_gzip, archive_read_support_filter_xz,
						 archive_read_support_filter_lzma, archive_read_support_format_7zip, archive_read_support_format_rar,
						 archive_read_support_format_rar5, archive_read_support_format_tar, archive_read_support_format_zip})
				{
					allow(m_packed);
				}
				constexpr size_t kReadAtOnce = 1 << 20;
				if (lseek(m_file->number, 0, SEEK_SET) || archive_read_open_fd(m_packed, m_file->number, kReadAtOnce) != ARCHIVE_OK)
				{
					Fail("this kind of file cannot be opened");
				}
			}

			const std::shared_ptr<const OpenFile> m_file;
			archive* m_packed = nullptr;
			archive_entry* m_entry = nullptr;
			int m_number = -1;
			int m_reader = 0; // goes up when somebody else reads
		};

		// Good until the archive goes on to another file.
		class ArchiveStream : public Stream
		{
		public:
			ArchiveStream(std::shared_ptr<Archive> archive, int number, int64_t size)
				: m_archive(std::move(archive)), m_reader(m_archive->GoTo(number)), m_left(size)
			{
			}

			size_t Read(void* to, size_t size) override
			{
				const size_t came = m_archive->Read(m_reader, to, size);
				m_left -= int64_t(came);
				if (m_left < 0 || (!came && size && m_left))
				{
					FailDamaged();
				}
				return came;
			}

		private:
			const std::shared_ptr<Archive> m_archive;
			const int m_reader;
			int64_t m_left;
		};

		class ArchivedFile : public SuppliedFile
		{
		public:
			ArchivedFile(std::shared_ptr<Archive> archive, const std::string& path, int64_t size, int number)
				: SuppliedFile(path, size, number), m_archive(std::move(archive))
			{
			}

			std::unique_ptr<Stream> Open() const override { return std::make_unique<ArchiveStream>(m_archive, order, size); }

		private:
			const std::shared_ptr<Archive> m_archive;
		};
	} // namespace

	FileList ListArchive(std::shared_ptr<const OpenFile> file, const std::string& pathBefore)
	{
		const auto archive = std::make_shared<Archive>(std::move(file));
		FileList files;
		while (archive->Next())
		{
			if (archive->Size() >= 0)
			{
				files.push_back(
					std::make_shared<ArchivedFile>(archive, pathBefore + archive->Name(), archive->Size(), archive->Number()));
			}
		}
		return files;
	}
} // namespace files
