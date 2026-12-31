// A file system of pack files (0x5C bytes): the table of contents
// "<name>.toc" (SlPackFileTOCEntry.h) and the packs "<name>.M00", "<name>.M01", ... it names,
// under a mount path. IsReady loads them step by step (state 8 is ready); the second constructor
// takes a table and pack handles already in memory (ready at once). A name is looked up below the
// mount path by its parts' hashes; names above it list the mount path's next part as a directory.
#include "SlFile.h"
#include "SlFileHandle.h"
#include "SlFileHandlePackFile.h"
#include "SlFileSystemPackFile.h"
#include "SlFileDevice.h"
#include "SlMemory/Common/SlMemory.h"
#include "SlPackFileTOCEntry.h"
#include "SlCore/Common/SlStringT.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <vector>

char SlPackFile_NormalisePathChar(char c);
bool SlPackFile_PathCharsEqual(char a, char b);
void SlPackFile_UnmungeData(unsigned char* data, unsigned int size);

namespace
{
	const unsigned int kOpenFlags = SlFileHandle::kFlag_Read;          // SlFile::OpenBinary's flags for the table and the packs
	const unsigned int kJobPriority = 2;
	// the load steps (m_state, one a call of IsReady); Guessed: the names, from each step's work
	enum
	{
		kState_OpenTOC,
		kState_WaitTOCOpen,
		kState_ReadTOC,
		kState_WaitTOCRead,
		kState_WaitTOCClose,
		kState_UnmungeTOC,
		kState_OpenPacks,
		kState_WaitPacksOpen,
		kState_Ready
	};
}

const unsigned char SlPackFileHeader::MUNGED_IDENT[16] = { 136, 186, 0, 126, 105, 70, 218, 208, 254, 151, 1, 166, 150, 187, 91, 26 }; // 0x00A5AE40 (the munged signature)
// The unmunge key. It isn't in this source: the port's host takes it out of the player's own PC program before the game starts
// (mobile/host/image/program_keys.cpp). So it isn't const, or the compiler could count on the zeroes.
unsigned char g_random[1024]; // 0x00A5AE50

// SlPackFilePathCharIsSeparator
static bool SlPackFilePathCharIsSeparator(char c)
{
	return c == '\\' || c == '/';
}

// the handle's last operation was its open (1) and it went well
bool IsHandleJustOpened(SlFileHandle* handle)
{
	return handle->GetLastOperation() == 1 && handle->GetLastStatus() == 0;
}

// Construction: the names and nothing loaded; the second constructor copies the table (unmunged)
// and the pack handles it is given.
void SlFileSystemPackFile::Construct(const SlStringT<char>& name, const SlStringT<char>& mountPath)
{
	m_state = kState_OpenTOC;
	m_name = name;
	m_pTOCHandle = 0;
	m_pTOC = 0;
	m_tocSize = 0;
	m_ppPackHandles = 0;
	m_mountPath = mountPath;
	m_ownsPackHandles = true;
}

SlFileSystemPackFile::SlFileSystemPackFile(const SlStringT<char>& name, const SlStringT<char>& mountPath, bool ownsPackHandles)
{
	Construct(name, mountPath);
	m_ownsPackHandles = ownsPackHandles;
}

SlFileSystemPackFile::SlFileSystemPackFile(const SlStringT<char>& name, const SlStringT<char>& mountPath, const void* toc, unsigned int tocSize,
	SlFileHandle** packHandles, bool ownsPackHandles)
{
	Construct(name, mountPath);
	m_state = kState_Ready;
	m_tocSize = tocSize;
	m_pTOC = static_cast<SlPackFileHeader*>(operator new[](tocSize));
	memcpy(m_pTOC, toc, tocSize);
	MaybeUnmungeTOCData(m_pTOC, m_tocSize);
	m_ppPackHandles = new SlFileHandle * [m_pTOC->m_numPackFiles];
	memcpy(m_ppPackHandles, packHandles, m_pTOC->m_numPackFiles * sizeof(SlFileHandle*));
	m_ownsPackHandles = ownsPackHandles;
}

// a table that starts with the munged signature (16 bytes) is unmunged in place
void SlFileSystemPackFile::MaybeUnmungeTOCData(void* data, unsigned int size)
{
	if (memcmp(data, SlPackFileHeader::MUNGED_IDENT, sizeof(SlPackFileHeader::MUNGED_IDENT)) != 0)
	{
		return;
	}
	SlPackFile_UnmungeData(static_cast<unsigned char*>(data), size);
}

// the packs are closed and deleted when they are this file system's
SlFileSystemPackFile::~SlFileSystemPackFile()
{
	if (m_pTOC != 0)
	{
		if (m_ownsPackHandles)
		{
			for (unsigned int i = 0; i < m_pTOC->m_numPackFiles; ++i)
			{
				if (m_ppPackHandles[i] != 0)
				{
					m_ppPackHandles[i]->Close(0, 0);
					SlFile::DeleteHandle(m_ppPackHandles[i]);
				}
			}
		}
		operator delete[](m_pTOC);
	}
	delete[] m_ppPackHandles;
}

const char* SlFileSystemPackFile::GetName() const
{
	return m_name.AsChar();
}

// Loading, one step a call: open the table, read it once open, close and delete its handle once
// the read and the close are done, unmunge it, open every pack, wait for them all to be open.
bool SlFileSystemPackFile::IsReady()
{
	switch (m_state)
	{
	case kState_OpenTOC:
	{
		SlStringT<char> tocName(m_name);
		tocName += ".toc";
		SlFileDevice device = SlFileDevice_Disk;
		m_pTOCHandle = SlFile::OpenBinary(tocName, kOpenFlags, device, kJobPriority, 0);
		m_state = kState_WaitTOCOpen;
		break;
	}
	case kState_WaitTOCOpen:
		if (IsHandleJustOpened(m_pTOCHandle))
		{
			m_state = kState_ReadTOC;
		}
		break;
	case kState_ReadTOC:
		m_tocSize = m_pTOCHandle->GetSize();
		m_pTOC = static_cast<SlPackFileHeader*>(operator new[](m_tocSize));
		m_pTOCHandle->Read(m_pTOC, m_tocSize, 0, 0, 0);
		m_state = kState_WaitTOCRead;
		break;
	case kState_WaitTOCRead:
		if (m_pTOCHandle->GetNumJobs() == 0)
		{
			m_pTOCHandle->Close(0, 0);
			m_state = kState_WaitTOCClose;
		}
		break;
	case kState_WaitTOCClose:
		if (m_pTOCHandle->GetNumJobs() == 0)
		{
			SlFile::DeleteHandle(m_pTOCHandle);
			m_pTOCHandle = 0;
			m_state = kState_UnmungeTOC;
		}
		break;
	case kState_UnmungeTOC:
		MaybeUnmungeTOCData(m_pTOC, m_tocSize);
		m_state = kState_OpenPacks;
		break;
	case kState_OpenPacks:
		m_ppPackHandles = new SlFileHandle * [m_pTOC->m_numPackFiles];
		for (unsigned int i = 0; i < m_pTOC->m_numPackFiles; ++i)
		{
			char packName[100];
			sprintf_s(packName, sizeof(packName), "%s.M%02u", m_name.AsChar(), i);
			SlFileDevice device = SlFileDevice_Disk;
			m_ppPackHandles[i] = SlFile::OpenBinary(SlStringT<char>(packName), kOpenFlags, device, kJobPriority, 0);
		}
		m_state = kState_WaitPacksOpen;
		break;
	case kState_WaitPacksOpen:
		for (unsigned int i = 0; i < m_pTOC->m_numPackFiles; ++i)
		{
			SlFileHandle* const pack = m_ppPackHandles[i];
			if (pack->GetLastOperation() != 1 || pack->GetLastStatus() != 0)
			{
				return false;
			}
		}
		m_state = kState_Ready;
		break;
	case kState_Ready:
		return true;
	}
	return false;
}

// The entry of a name: the name must start with the mount path; the rest is looked up part by
// part from the root (0 when a part is missing or a file has parts below it). A name that is a
// shorter part of the mount path has no entry, but (when asked) the mount path's next part is
// listed as a directory name.
const SlPackFileTOCEntry* SlFileSystemPackFile::FindTOCEntryByName(const SlStringT<char>& name, bool listMountPart,
	std::vector<SlStringT<char> >* names) const
{
	unsigned int i = 0;
	for (; i < m_mountPath.GetLength() && i < name.GetLength(); ++i)
	{
		if (!SlPackFile_PathCharsEqual(name.AsChar()[i], m_mountPath.AsChar()[i]))
		{
			return 0;
		}
	}
	const unsigned int mountLength = m_mountPath.GetLength();
	if (i == mountLength)
	{
		const char* part = name.AsChar() + i;
		const SlPackFileTOCEntry* entry = m_pTOC->GetTOCEntryByIndex(0);
		for (;;)
		{
			while (SlPackFilePathCharIsSeparator(*part))
			{
				++part;
			}
			if (*part == '\0')
			{
				return entry;
			}
			if ((entry->m_flags & kTOCEntry_Directory) == 0)
			{
				return 0;
			}
			const char* end = part;
			while (*end != '\0' && !SlPackFilePathCharIsSeparator(*end))
			{
				++end;
			}
			unsigned int hash = kFnvOffsetBasis;
			for (; part != end; ++part)
			{
				hash = hash * 0x01000193 ^ SlPackFile_NormalisePathChar(*part);
			}
			const unsigned int count = entry->m_childCount;
			if (count == 0)
			{
				return 0;
			}
			const SlPackFileTOCEntry* child = m_pTOC->GetTOCEntryByIndex(entry->m_firstChild);
			unsigned int k = 0;
			while (child->m_hash != hash)
			{
				++k;
				++child;
				if (k >= count)
				{
					return 0;
				}
			}
			entry = child;
		}
	}
	if (i == 0 || (i < mountLength && SlPackFilePathCharIsSeparator(m_mountPath.AsChar()[i])))
	{
		unsigned int end = i != 0 ? i + 1 : 0;
		while (end < mountLength && !SlPackFilePathCharIsSeparator(m_mountPath.AsChar()[end]))
		{
			++end;
		}
		if (listMountPart && names != 0)
		{
			names->push_back(m_mountPath.SubString(0, end));
		}
	}
	return 0;
}

// a handle of a file in one of the packs
SlFileHandle* SlFileSystemPackFile::CreateFileHandle(const SlStringT<char>& name, unsigned int)
{
	const SlPackFileTOCEntry* const entry = FindTOCEntryByName(name, false, 0);
	if (entry != 0 && (entry->m_flags & kTOCEntry_Directory) == 0)
	{
		return new SlFileHandlePackFile(entry, m_ppPackHandles[entry->m_packIndex], name);
	}
	return 0;
}

bool SlFileSystemPackFile::GetFileSize(unsigned int& size, const SlStringT<char>& name) const
{
	const SlPackFileTOCEntry* const entry = FindTOCEntryByName(name, false, 0);
	if (entry != 0)
	{
		if ((entry->m_flags & kTOCEntry_Directory) == 0)
		{
			size = entry->m_size;
			return true;
		}
		size = 0;
	}
	return false;
}

// the directory's subdirectories (or files) as paths: the directory, a '/' and the name (or
// "#<hash>" in a table without names)
void SlFileSystemPackFile::GetThingNamesInDirectory(std::vector<SlStringT<char> >* names, const SlStringT<char>& path, bool directories) const
{
	const SlPackFileTOCEntry* const directory = FindTOCEntryByName(path, directories, names);
	if (directory == 0 || (directory->m_flags & kTOCEntry_Directory) == 0)
	{
		return;
	}
	for (unsigned int i = 0; i < directory->m_childCount; ++i)
	{
		const SlPackFileTOCEntry* const child = m_pTOC->GetTOCEntryByIndex(directory->m_firstChild + i);
		if (((child->m_flags & kTOCEntry_Directory) != 0) != directories)
		{
			continue;
		}
		SlStringT<char> entry(path);
		SlStringT<char>& text = entry;
		if (text.m_pData != 0 && text.m_pData[0] != '\0' && !SlPackFilePathCharIsSeparator(text.AsChar()[text.GetLength() - 1]))
		{
			text += "/";
		}
		if (m_pTOC->m_namesOffset == 0)
		{
			char hashName[50];
			sprintf_s(hashName, sizeof(hashName), "#%u", child->m_hash);
			text += hashName;
		}
		else
		{
			text += m_pTOC->GetName(*child);
		}
		names->push_back(entry);
	}
}

void SlFileSystemPackFile::GetDirectoryNamesInDirectory(std::vector<SlStringT<char> >* names, const SlStringT<char>& path) const
{
	GetThingNamesInDirectory(names, path, true);
}

void SlFileSystemPackFile::GetFileNamesInDirectory(std::vector<SlStringT<char> >* names, const SlStringT<char>& path) const
{
	GetThingNamesInDirectory(names, path, false);
}

bool SlFileSystemPackFile::DoesDirectoryExist(const SlStringT<char>& path) const
{
	const SlPackFileTOCEntry* const entry = FindTOCEntryByName(path, false, 0);
	if (entry == 0)
	{
		return false;
	}
	return (entry->m_flags & kTOCEntry_Directory) == 1;
}

bool SlFileSystemPackFile::DoesFileExist(const SlStringT<char>& name) const
{
	const SlPackFileTOCEntry* const entry = FindTOCEntryByName(name, false, 0);
	if (entry == 0)
	{
		return false;
	}
	return (entry->m_flags & kTOCEntry_Directory) == 0;
}

// a path character as the table hashes it: '/' for '\', else lower case
char SlPackFile_NormalisePathChar(char c)
{
	if (c == '\\')
	{
		return '/';
	}
	return tolower(c);
}

// two path characters equal as the table compares them ('\' as '/', any case)
bool SlPackFile_PathCharsEqual(char a, char b)
{
	const char left = a == '\\' ? '/' : static_cast<char>(tolower(a));
	if (b == '\\')
	{
		return left == '/';
	}
	return left == static_cast<char>(tolower(b));
}

// munged data restored: each byte XORed with the key byte, its nibbles swapped
void SlPackFile_UnmungeData(unsigned char* data, unsigned int size)
{
	for (unsigned int i = 0; i < size; ++i)
	{
		const unsigned char key = g_random[i & 0x3FF];
		data[i] ^= static_cast<unsigned char>(key << 4 | key >> 4);
	}
}
