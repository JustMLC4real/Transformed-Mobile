// The save game: in Steam's remote storage on the PC, as files in a folder of the app here. The host gives the folder
// in the variable SASRT_SAVE.
#include <windows.h>
#include <steam_api.h>

namespace
{
	// (good until the same thread asks again)
	const char* Path(const char* name)
	{
		static thread_local char path[300];
		snprintf(path, sizeof path, "%s/%s", getenv("SASRT_SAVE"), name);
		return path;
	}

	const int kMostFiles = 64;

	struct Entry
	{
		char m_name[260];
		int m_size;
	} g_entries[kMostFiles];

	int g_count;

	void List()
	{
		g_count = 0;
		WIN32_FIND_DATAA found;
		const HANDLE find = FindFirstFileExA(Path("*"), FindExInfoStandard, &found, FindExSearchNameMatch, 0, 0);
		if (find == INVALID_HANDLE_VALUE)
		{
			return;
		}
		do
		{
			if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && g_count < kMostFiles)
			{
				strcpy_s(g_entries[g_count].m_name, found.cFileName);
				g_entries[g_count++].m_size = found.nFileSizeLow;
			}
		} while (FindNextFileA(find, &found));
		FindClose(find);
	}
} // namespace

// Written beside the old file first, so that a stop halfway leaves the old save.
bool ISteamRemoteStorage::FileWrite(const char* name, const void* data, int32 size)
{
	char temporary[320];
	snprintf(temporary, sizeof temporary, "%s.new", Path(name));
	FILE* const file = fopen(temporary, "wb");
	if (!file)
	{
		return false;
	}
	const bool isWritten = fwrite(data, 1, size, file) == (size_t)size;
	if (fclose(file) != 0 || !isWritten)
	{
		return false;
	}
	return rename(temporary, Path(name)) == 0;
}

int32 ISteamRemoteStorage::FileRead(const char* name, void* data, int32 size)
{
	FILE* const file = fopen(Path(name), "rb");
	if (!file)
	{
		return 0;
	}
	const int32 length = (int32)fread(data, 1, size, file);
	fclose(file);
	return length;
}

bool ISteamRemoteStorage::FileExists(const char* name)
{
	FILE* const file = fopen(Path(name), "rb");
	if (file)
	{
		fclose(file);
	}
	return file != 0;
}

bool ISteamRemoteStorage::FileDelete(const char* name)
{
	return remove(Path(name)) == 0;
}

int32 ISteamRemoteStorage::GetFileCount()
{
	List();
	return g_count;
}

const char* ISteamRemoteStorage::GetFileNameAndSize(int number, int32* size)
{
	if (number < 0 || number >= g_count)
	{
		return "";
	}
	*size = g_entries[number].m_size;
	return g_entries[number].m_name;
}
