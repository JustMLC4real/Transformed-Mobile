#include "package_file.h"
#include <algorithm>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sound
{
	std::shared_ptr<const FilePart> FilePart::Open(int file, size_t offset, size_t size)
	{
		const size_t kPage = size_t(sysconf(_SC_PAGESIZE));
		const size_t start = offset / kPage * kPage;
		const size_t mappedSize = offset - start + size;
		void* const mapped = mmap(nullptr, mappedSize, PROT_READ, MAP_PRIVATE, file, off_t(start));
		if (mapped == MAP_FAILED)
		{
			return nullptr;
		}
		const std::shared_ptr<FilePart> part(new FilePart);
		part->m_mapped = mapped;
		part->m_mappedSize = mappedSize;
		part->m_data = static_cast<const uint8_t*>(mapped) + (offset - start);
		return part;
	}

	FilePart::~FilePart()
	{
		if (m_mapped)
		{
			munmap(m_mapped, m_mappedSize);
		}
	}

	void ReadAhead(const uint8_t* data, size_t size)
	{
		const size_t kMost = 1 << 20;
		const uintptr_t page = uintptr_t(sysconf(_SC_PAGESIZE));
		const uintptr_t at = reinterpret_cast<uintptr_t>(data), start = at / page * page;
		madvise(reinterpret_cast<void*>(start), at - start + std::min(size, kMost), MADV_WILLNEED);
	}

	PackageFile::PackageFile(const std::string& path) : m_file(open(path.c_str(), O_RDONLY | O_CLOEXEC))
	{
		struct stat status;
		if (m_file >= 0 && !fstat(m_file, &status))
		{
			m_size = size_t(status.st_size);
		}
	}

	PackageFile::~PackageFile()
	{
		if (m_file >= 0)
		{
			close(m_file);
		}
	}

	std::shared_ptr<const FilePart> PackageFile::Part(size_t offset, size_t size) const
	{
		const bool isInFile = size && offset < m_size && size <= m_size - offset;
		return isInFile ? FilePart::Open(m_file, offset, size) : nullptr;
	}
} // namespace sound
