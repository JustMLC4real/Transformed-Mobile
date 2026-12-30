// The C library's functions that take the name of a file: the game's names are those of Windows. What it does with an
// open file goes straight to Android's own library.
#include "guest.h"

namespace
{
	FILE* C_fopen(const char* name, const char* mode)
	{
		const bool isForWriting = strpbrk(mode, "wa+") != nullptr;
		return fopen(HostPath(name, isForWriting).c_str(), mode);
	}

	int C_remove(const char* name)
	{
		return remove(HostPath(name, true).c_str());
	}

	int C_rename(const char* from, const char* to)
	{
		return rename(HostPath(from, true).c_str(), HostPath(to, true).c_str());
	}

	const Export crtFiles[] = {
		{"fopen", (void*)&C_fopen},
		{"remove", (void*)&C_remove},
		{"rename", (void*)&C_rename},
	};
	EXPORTS(crtFiles);
} // namespace
