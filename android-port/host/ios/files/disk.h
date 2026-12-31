// Files on the device.
#pragma once
#include <cstdint>
#include <string>

namespace files
{
	int64_t SizeOf(const std::string& path); // below 0: it isn't there, or not a file
	bool IsThere(const std::string& path);
	bool IsSame(const std::string& path, const std::string& other); // both are the same file on the disk
	int64_t FreeSpace(const std::string& folder);
} // namespace files
