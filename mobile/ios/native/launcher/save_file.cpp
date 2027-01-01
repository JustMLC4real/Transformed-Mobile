#include "save_file.h"
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
	constexpr size_t kSize = 600064;
	constexpr uint32_t kKind = 2; // what the head says of the kind of file

	bool HasSize(const std::string& path)
	{
		struct stat its;
		return !stat(path.c_str(), &its) && size_t(its.st_size) == kSize;
	}
} // namespace

std::string ReadFile(const std::string& path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

bool WriteFile(const std::string& path, const std::string& data)
{
	const std::string fresh = path + ".new";
	std::ofstream file(fresh, std::ios::binary);
	file << data;
	file.close();
	return file && !rename(fresh.c_str(), path.c_str());
}

SaveFile::SaveFile(const std::string& files)
	: m_own{files + "/save/" + kName, files + "/save_before.bin"},
	  m_unlocked{UnlockedFolder(files) + "/" + kName, files + "/save_unlocked_before.bin"}
{
	mkdir((files + "/save").c_str(), 0770);
	mkdir(UnlockedFolder(files).c_str(), 0770);
}

bool SaveFile::IsThere() const
{
	return HasSize(m_own.now);
}

bool SaveFile::IsAnyThere() const
{
	return IsThere() || HasSize(m_unlocked.now);
}

bool SaveFile::HasPrevious() const
{
	return HasSize(m_own.before) || HasSize(m_unlocked.before);
}

// The size, the kind and the sum of all that follows (SeMemoryCardManager.cpp). The head is four numbers: that sum, the
// kind, a sum of the data, and how many bytes of data.
bool SaveFile::IsGood(const std::string& data)
{
	if (data.size() != kSize)
	{
		return false;
	}
	const auto number = [&](size_t place)
	{
		uint32_t value;
		memcpy(&value, data.data() + place * 4, sizeof(value));
		return value;
	};
	const size_t count = number(3) / 4 + 4;
	if (number(1) != kKind || count <= 4 || count > kSize / 4)
	{
		return false;
	}
	uint32_t sum = 0;
	for (size_t i = 1; i < count; ++i)
	{
		sum += number(i);
	}
	return sum == number(0);
}

bool SaveFile::ReplaceBy(const std::string& data) const
{
	return (!IsThere() || WriteFile(m_own.before, ReadFile(m_own.now))) && WriteFile(m_own.now, data);
}

bool SaveFile::RestorePrevious() const
{
	return Swap(m_own) && Swap(m_unlocked);
}

bool SaveFile::Swap(const Kept& kept)
{
	if (!HasSize(kept.before))
	{
		return true;
	}
	const std::string wanted = ReadFile(kept.before);
	return (!HasSize(kept.now) || WriteFile(kept.before, ReadFile(kept.now))) && WriteFile(kept.now, wanted);
}

bool SaveFile::Delete() const
{
	return PutAway(m_own) && PutAway(m_unlocked);
}

// What isn't a whole save is of no use to get back.
bool SaveFile::PutAway(const Kept& kept)
{
	if (HasSize(kept.now))
	{
		return !rename(kept.now.c_str(), kept.before.c_str());
	}
	return !unlink(kept.now.c_str()) || errno == ENOENT;
}
