// Windows' files and folders: opening, reading, writing and finding.
#include "kernel.h"
#include <algorithm>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
	// ---- opening

	const u32 kGenericRead = 0x80000000, kGenericWrite = 0x40000000;

	enum Creation : u32
	{
		kCreateNew = 1,
		kCreateAlways = 2,
		kOpenAlways = 4,
		kTruncateExisting = 5,
	};

	int OpenFlags(u32 access, u32 creation)
	{
		int flags = O_RDONLY;
		if (access & kGenericWrite)
		{
			flags = access & kGenericRead ? O_RDWR : O_WRONLY;
		}
		switch (creation)
		{
		case kCreateNew:
			return flags | O_CREAT | O_EXCL;
		case kCreateAlways:
			return flags | O_CREAT | O_TRUNC;
		case kOpenAlways:
			return flags | O_CREAT;
		case kTruncateExisting:
			return flags | O_TRUNC;
		default:
			return flags;
		}
	}

	bool IsFolder(int file)
	{
		struct stat about;
		return !fstat(file, &about) && S_ISDIR(about.st_mode);
	}

	// SASRT_FILES=1 tells in the log which files the game looked for in vain.
	void ReportNoFile(const char* name)
	{
		static const bool isWanted = getenv("SASRT_FILES") != nullptr;
		if (isWanted)
		{
			Log("no file: %s", name);
		}
	}

	Handle K_CreateFileA(const char* name, u32 access, u32, void*, u32 creation, u32, Handle)
	{
		const std::string path = HostPath(name, (access & kGenericWrite) != 0);
		const int flags = OpenFlags(access, creation);
		const ObjectRef object = std::make_shared<KernelObject>(KernelObject::kFile);
		object->file = open(path.c_str(), flags | O_CLOEXEC, 0660);
		if (object->file < 0)
		{
			t_lastError = errno == ENOENT   ? kErrorFileNotFound
						  : errno == EEXIST ? kErrorFileExists
											: kErrorAccessDenied;
			ReportNoFile(name);
			return kInvalidHandle;
		}
		if (IsFolder(object->file))
		{
			t_lastError = kErrorAccessDenied;
			return kInvalidHandle;
		}
		if (flags & O_CREAT)
		{
			ForgetFolderOf(path);
		}
		t_lastError = kNoError;
		return AddHandle(object);
	}

	int K_CreateDirectoryA(const char* name, void*)
	{
		const std::string path = HostPath(name, true);
		if (mkdir(path.c_str(), 0770))
		{
			t_lastError = errno == EEXIST ? kErrorAlreadyExists : kErrorPathNotFound;
			return 0;
		}
		ForgetFolderOf(path);
		return 1;
	}

	// ---- reading and writing

	ObjectRef FindFile(Handle handle)
	{
		const ObjectRef object = FindObject(handle);
		return object && object->file >= 0 ? object : ObjectRef();
	}

	int K_ReadFile(Handle handle, void* to, u32 size, u32* sizeRead, void*)
	{
		if (sizeRead)
		{
			*sizeRead = 0;
		}
		const ObjectRef object = FindFile(handle);
		if (!object)
		{
			return 0;
		}
		u32 done = 0;
		while (done < size)
		{
			const ssize_t came = read(object->file, static_cast<char*>(to) + done, size - done);
			if (came < 0 && errno == EINTR)
			{
				continue;
			}
			if (came < 0)
			{
				return 0;
			}
			if (!came) // the end of the file: that is no error
			{
				break;
			}
			done += u32(came);
		}
		if (sizeRead)
		{
			*sizeRead = done;
		}
		return 1;
	}

	int K_WriteFile(Handle handle, const void* from, u32 size, u32* sizeWritten, void*)
	{
		if (sizeWritten)
		{
			*sizeWritten = 0;
		}
		const ObjectRef object = FindFile(handle);
		if (!object)
		{
			return 0;
		}
		u32 done = 0;
		while (done < size)
		{
			const ssize_t went = write(object->file, static_cast<const char*>(from) + done, size - done);
			if (went < 0 && errno == EINTR)
			{
				continue;
			}
			if (went <= 0)
			{
				return 0;
			}
			done += u32(went);
		}
		if (sizeWritten)
		{
			*sizeWritten = done;
		}
		return 1;
	}

	// from: 0 the start, 1 where it is, 2 the end, as lseek has them.
	int K_SetFilePointerEx(Handle handle, i64 distance, i64* place, u32 from)
	{
		const ObjectRef object = FindFile(handle);
		if (!object)
		{
			return 0;
		}
		const i64 result = lseek64(object->file, distance, int(from));
		if (result < 0)
		{
			return 0;
		}
		if (place)
		{
			*place = result;
		}
		return 1;
	}

	// The older one, with the distance and the place in two halves.
	u32 K_SetFilePointer(Handle handle, i32 low, i32* high, u32 from)
	{
		const i64 distance = high ? i64(u64(u32(*high)) << 32 | u32(low)) : low;
		i64 place = 0;
		if (!K_SetFilePointerEx(handle, distance, &place, from))
		{
			t_lastError = kErrorInvalidParameter;
			return kFailed;
		}
		if (high)
		{
			*high = i32(place >> 32);
		}
		t_lastError = kNoError;
		return u32(place);
	}

	int K_GetFileSizeEx(Handle handle, i64* size)
	{
		const ObjectRef object = FindObject(handle);
		struct stat about;
		if (!object || fstat(object->file, &about))
		{
			return 0;
		}
		*size = about.st_size;
		return 1;
	}

	// ---- finding

	const u32 kAttributeFolder = 0x10, kAttributeNormal = 0x80;

	// WIN32_FIND_DATAA. The three times are of making, reading and writing, each in two halves.
	struct FindData
	{
		u32 attributes;
		u32 times[3][2];
		u32 sizeHigh, sizeLow;
		u32 reserved[2];
		char name[260], shortName[14];
	};

	static_assert(sizeof(FindData) == 320, "as the game has it");

	// * stands for anything, ? for one letter; upper and lower case are the same.
	bool Matches(const char* pattern, const char* name)
	{
		for (; *pattern; ++pattern, ++name)
		{
			if (*pattern == '*')
			{
				while (*++pattern == '*')
				{
				}
				if (!*pattern)
				{
					return true;
				}
				for (; *name; ++name)
				{
					if (Matches(pattern, name))
					{
						return true;
					}
				}
				return !strcmp(pattern, ".*"); // on Windows "*.*" is also a name without an ending
			}
			if (!*name)
			{
				return false;
			}
			const int kLowerCase = 32;
			if (*pattern != '?' && (*pattern | kLowerCase) != (*name | kLowerCase))
			{
				return false;
			}
		}
		return !*name;
	}

	bool TellNext(KernelObject& search, FindData* out)
	{
		if (search.nextName >= search.names.size())
		{
			t_lastError = kErrorNoMoreFiles;
			return false;
		}
		const std::string& name = search.names[search.nextName++];
		struct stat about = {};
		stat((search.folder + "/" + name).c_str(), &about);
		memset(out, 0, sizeof *out);
		out->attributes = S_ISDIR(about.st_mode) ? kAttributeFolder : kAttributeNormal;
		const u64 written = FileTime(about.st_mtime, 0);
		for (u32(&time)[2] : out->times)
		{
			memcpy(time, &written, sizeof time);
		}
		out->sizeHigh = u32(u64(about.st_size) >> 32);
		out->sizeLow = u32(about.st_size);
		strncpy(out->name, name.c_str(), sizeof out->name - 1);
		return true;
	}

	std::vector<std::string> NamesLike(const std::string& pattern, const std::string& folder)
	{
		std::vector<std::string> names;
		if (DIR* const open = opendir(folder.c_str()))
		{
			while (const dirent* const entry = readdir(open))
			{
				if (Matches(pattern.c_str(), entry->d_name))
				{
					names.push_back(entry->d_name);
				}
			}
			closedir(open);
		}
		return names;
	}

	Handle K_FindFirstFileExA(const char* windowsPattern, u32, FindData* out, u32, void*, u32)
	{
		std::string path = windowsPattern;
		std::replace(path.begin(), path.end(), '\\', '/');
		const size_t slash = path.rfind('/');
		const bool hasFolder = slash != std::string::npos;
		const std::string folder = hasFolder ? path.substr(0, slash) : ".";
		const std::string pattern = hasFolder ? path.substr(slash + 1) : path;

		const ObjectRef search = std::make_shared<KernelObject>(KernelObject::kFind);
		search->folder = HostPath(folder.c_str(), false);
		search->names = NamesLike(pattern == "*.*" ? "*" : pattern, search->folder);
		if (!TellNext(*search, out))
		{
			t_lastError = kErrorFileNotFound;
			return kInvalidHandle;
		}
		return AddHandle(search);
	}

	int K_FindNextFileA(Handle handle, FindData* out)
	{
		const ObjectRef search = FindObject(handle);
		return search && TellNext(*search, out);
	}

	const Export kernelFiles[] = {
		KERNEL_EXPORT(CreateFileA),
		KERNEL_EXPORT(CreateDirectoryA),
		KERNEL_EXPORT(ReadFile),
		KERNEL_EXPORT(WriteFile),
		KERNEL_EXPORT(SetFilePointer),
		KERNEL_EXPORT(SetFilePointerEx),
		KERNEL_EXPORT(GetFileSizeEx),
		KERNEL_EXPORT(FindFirstFileExA),
		KERNEL_EXPORT(FindNextFileA),
		{"FindClose", (void*)&K_CloseHandle},
	};
	EXPORTS(kernelFiles);
} // namespace
