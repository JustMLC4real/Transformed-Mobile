#include "files/supplied_file.h"
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace files
{
	void Document::Delete() const
	{
		unlink(path.c_str());
	}

	bool Document::IsOnDiskOf(const std::string& folder) const
	{
		struct stat mine = {}, its = {};
		return !stat(path.c_str(), &mine) && !stat(folder.c_str(), &its) && mine.st_dev == its.st_dev;
	}

	std::string SuppliedFile::ReadAll(int64_t most) const
	{
		if (!m_kept.empty())
		{
			return m_kept;
		}
		if (size > most)
		{
			throw std::runtime_error(path);
		}
		std::string data(size_t(size), '\0');
		Open()->ReadAll(data.data(), data.size());
		if (IsInOrder())
		{
			m_kept = data;
		}
		return data;
	}
} // namespace files
