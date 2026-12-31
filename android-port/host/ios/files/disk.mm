#include "files/disk.h"
#import <Foundation/Foundation.h>
#include <sys/stat.h>
#include <unistd.h>

namespace files
{
	int64_t SizeOf(const std::string& path)
	{
		struct stat about = {};
		return !stat(path.c_str(), &about) && S_ISREG(about.st_mode) ? about.st_size : -1;
	}

	bool IsThere(const std::string& path)
	{
		return !access(path.c_str(), F_OK);
	}

	bool IsSame(const std::string& path, const std::string& other)
	{
		struct stat its = {}, others = {};
		return !stat(path.c_str(), &its) && !stat(other.c_str(), &others) && its.st_dev == others.st_dev &&
			   its.st_ino == others.st_ino;
	}

	// (with what iOS can clear away when somebody needs it)
	int64_t FreeSpace(const std::string& folder)
	{
		NSURL* const url = [NSURL fileURLWithPath:@(folder.c_str())];
		NSNumber* free = nil;
		[url getResourceValue:&free forKey:NSURLVolumeAvailableCapacityForImportantUsageKey error:nil];
		return free.longLongValue;
	}
} // namespace files
