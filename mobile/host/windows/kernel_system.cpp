// The rest of what the game uses of kernel32 and its neighbours: what it asks about the computer and itself, its
// messages, and a few functions that have nothing to do here.
#include "kernel.h"
#include "run.h"
#include "next_game.h"
#include <algorithm>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <unistd.h>

namespace
{
	// ---- the program and its libraries

	// The numbers that stand for them; the game only hands them back.
	const Handle kGameModule = 0x400000, kUserModule = 0x500000, kKernelModule = 0x600000;

	Handle K_GetModuleHandleA(const char* name)
	{
		if (!name)
		{
			return kGameModule;
		}
		if (!strcasecmp(name, "user32.dll") || !strcasecmp(name, "user32"))
		{
			return kUserModule;
		}
		return !strncasecmp(name, "kernel32", 8) ? kKernelModule : 0;
	}

	Handle K_GetModuleHandleW(const u16* name)
	{
		return name ? kKernelModule : kGameModule;
	}

	void* K_GetProcAddress(Handle module, const char* name)
	{
		if (module == kGameModule || !module)
		{
			return nullptr;
		}
		void* const address = HostFunction(name);
		if (!address)
		{
			Log("GetProcAddress: no %s", name);
		}
		return address;
	}

	// The game only takes the colour of the Dreamcast's logo from the country, by a table of its own. That has South America
	// with the blue one, while all of the Americas are to have the orange one here, and it hasn't all of Europe.
	std::string CountryForGame(const std::string& country)
	{
		const auto isIn = [&](const char* countries) { return country.size() == 2 && strstr(countries, country.c_str()); };
		return isIn("AR BR CL CO PE") ? "US" : isIn("AD AL BA BY EE FO GI LI LT LV MC MD ME MK RS SM VA XK") ? "GB" : country;
	}

	// The player's country, which the app knows (SASRT_COUNTRY: two letters). The game looks for what is after the '-'.
	int K_GetUserDefaultLocaleName(u16* name, int most)
	{
		const char* const country = getenv("SASRT_COUNTRY");
		const std::string text = "en-" + CountryForGame(country ? country : "");
		if (most <= int(text.size()))
		{
			return 0;
		}
		std::copy_n(text.c_str(), text.size() + 1, name);
		return int(text.size()) + 1;
	}

	const char* K_GetCommandLineA()
	{
		return g_commandLine.c_str();
	}

	// Returns the text's length, or the room it needs when that is more than there is.
	u32 K_GetEnvironmentVariableA(const char* name, char* out, u32 size)
	{
		const char* const value = getenv(name);
		if (!value)
		{
			t_lastError = kErrorVariableNotFound;
			return 0;
		}
		const u32 length = u32(strlen(value));
		if (length + 1 > size)
		{
			return length + 1;
		}
		memcpy(out, value, length + 1);
		return length;
	}

	u32 K_GetEnvironmentVariableW(const u16* wideName, u16* out, u32 size)
	{
		char name[200], value[1024];
		size_t length = 0;
		for (; wideName[length] && length + 1 < sizeof name; ++length)
		{
			name[length] = char(wideName[length]);
		}
		name[length] = 0;
		const u32 result = K_GetEnvironmentVariableA(name, value, sizeof value);
		if (!result || result + 1 > size)
		{
			return result;
		}
		for (u32 i = 0; i <= result; ++i)
		{
			out[i] = u8(value[i]);
		}
		return result;
	}

	// The game wants to start itself again, after a change of settings.
	int K_CreateProcessA()
	{
		Log("the game asked for a restart");
		return 0;
	}

	void K_ExitProcess(u32 code)
	{
		Log("the game ended: %u", code);
		EndGame(int(code));
	}

	Handle K_GetCurrentProcess()
	{
		return ~Handle(0);
	}

	Handle K_FindResourceA(Handle, const char* name, const char*)
	{
		const uintptr_t kLastNumber = 0xFFFF; // up to here it is a number, and from there the address of a name
		if (uintptr_t(name) > kLastNumber)
		{
			Log("resource %s: not available", name);
		}
		return 0;
	}

	// ---- the computer

	// SYSTEM_INFO
	struct SystemInfo
	{
		u32 processorKind, pageSize;
		u64 lowestAddress, highestAddress, processors;
		u32 processorCount, processorType, mapStep, processorVersion;
	};

	void K_GetSystemInfo(SystemInfo* out)
	{
		const u32 kX64 = 8664;
		const u32 count = u32(sysconf(_SC_NPROCESSORS_CONF));
		*out = {0, 4096, 0x10000, 0x7FFFFFFEFFFF, (1ull << count) - 1, count, kX64, 0x10000, 0};
	}

	int K_GetProcessAffinityMask(Handle, u64* ofProcess, u64* ofSystem)
	{
		const int count = int(sysconf(_SC_NPROCESSORS_CONF));
		*ofProcess = *ofSystem = (1ull << count) - 1;
		return 1;
	}

	// The start of OSVERSIONINFOEXA
	struct WindowsVersion
	{
		u32 size, major, minor, build, platform;
		char servicePack[4];
	};

	int K_GetVersionExA(WindowsVersion* out)
	{
		*out = {out->size, 6, 1, 7601, 2, {}}; // Windows 7
		return 1;
	}

	int K_GetUserNameA(char* out, u32* size)
	{
		strncpy(out, "Player", *size);
		*size = 7;
		return 1;
	}

	// Whichever folder is asked for: the one for the saved game.
	i32 K_SHGetFolderPathW(Handle, i32, Handle, u32, u16* out)
	{
		const size_t kLongest = 259;
		const size_t length = std::min(g_saveFolder.size(), kLongest);
		for (size_t i = 0; i < length; ++i)
		{
			out[i] = u8(g_saveFolder[i]);
		}
		out[length] = 0;
		return 0;
	}

	// Called once, for the one large block that the game's own memory manager divides.
	std::vector<std::pair<void*, size_t>> g_regions; // for the game's own heaps

	void* K_VirtualAlloc(void* at, size_t size, u32, u32)
	{
		if (at) // it only wants to use what it has already
		{
			return at;
		}
		void* const memory = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		Log("VirtualAlloc %zu MB: %p", size >> 20, memory);
		if (memory == MAP_FAILED)
		{
			return nullptr;
		}
		g_regions.emplace_back(memory, size);
		return memory;
	}

	u32 K_GetProcessHeaps(u32, Handle*)
	{
		return 0;
	}

	int K_HeapValidate(Handle, u32, const void*)
	{
		return 1;
	}

	// ---- text

	// Writes UTF-16, or only counts it.
	class WideText
	{
	public:
		WideText(u16* out, i32 room) : m_out(room ? out : nullptr), m_room(room) {}

		void Add(u32 character)
		{
			if (character < 0x10000)
			{
				AddUnit(character);
				return;
			}
			character -= 0x10000;
			AddUnit(0xD800 | character >> 10);
			AddUnit(0xDC00 | (character & 0x3FF));
		}

		int Length() const { return m_length; }

	private:
		void AddUnit(u32 unit)
		{
			if (m_out && m_length < m_room)
			{
				m_out[m_length] = u16(unit);
			}
			++m_length;
		}

		u16* const m_out;
		const i32 m_room;
		int m_length = 0;
	};

	// Takes one character of UTF-8.
	u32 TakeUtf8(const u8*& text, const u8* end)
	{
		u32 character = *text++;
		if (character < 0xC0)
		{
			return character;
		}
		int more = character >= 0xF0 ? 3 : character >= 0xE0 ? 2 : 1;
		character &= 0x3F >> more;
		for (; more && text < end; --more)
		{
			character = character << 6 | (*text++ & 0x3F);
		}
		return character;
	}

	// room 0: only tells how long it will be. In another code page than UTF-8 every byte is a letter.
	int K_MultiByteToWideChar(u32 codePage, u32, const char* text, i32 length, u16* out, i32 room)
	{
		const u32 kUtf8 = 65001;
		if (length < 0)
		{
			length = i32(strlen(text)) + 1;
		}
		WideText wide(out, room);
		const u8* at = reinterpret_cast<const u8*>(text);
		const u8* const end = at + length;
		while (at < end)
		{
			wide.Add(codePage == kUtf8 ? TakeUtf8(at, end) : *at++);
		}
		return room && wide.Length() > room ? 0 : wide.Length();
	}

	// ---- messages and errors

	void K_OutputDebugStringA(const char* text)
	{
		size_t length = strlen(text);
		while (length && (text[length - 1] == '\n' || text[length - 1] == '\r'))
		{
			--length;
		}
		if (length)
		{
			Log("[game] %.*s", int(length), text);
		}
	}

	void K_OutputDebugStringW(const u16* wideText)
	{
		std::string text;
		for (; *wideText; ++wideText)
		{
			text += char(*wideText);
		}
		K_OutputDebugStringA(text.c_str());
	}

	void K_RaiseException(u32 code, u32, u32, const u64*)
	{
		const u32 kThreadName = 0x406D1388; // Visual C++'s way to tell a debugger what a thread is called
		if (code != kThreadName)
		{
			Log("exception %x raised", code);
		}
	}

	int K_IsDebuggerPresent()
	{
		return 0;
	}

	void h_Fatal(const char* text)
	{
		Fatal("the game stopped: %s", text);
	}

	// ---- COM, which has no objects to offer

	i32 K_CoInitialize()
	{
		return 0;
	}

	void K_CoUninitialize() {}

	i32 K_CoCreateInstance(void*, void*, u32, void*, void** out)
	{
		const u32 kClassNotRegistered = 0x80040154;
		if (out)
		{
			*out = nullptr;
		}
		return i32(kClassNotRegistered);
	}

	Handle K_Zero()
	{
		return 0;
	}

	const Export kernelSystem[] = {
		KERNEL_EXPORT(GetModuleHandleA),
		KERNEL_EXPORT(GetModuleHandleW),
		{"LoadLibraryA", (void*)&K_GetModuleHandleA},
		KERNEL_EXPORT(GetProcAddress),
		KERNEL_EXPORT(GetUserDefaultLocaleName),
		KERNEL_EXPORT(GetCommandLineA),
		KERNEL_EXPORT(GetEnvironmentVariableA),
		KERNEL_EXPORT(GetEnvironmentVariableW),
		KERNEL_EXPORT(CreateProcessA),
		KERNEL_EXPORT(ExitProcess),
		KERNEL_EXPORT(GetCurrentProcess),
		KERNEL_EXPORT(FindResourceA),
		{"LoadResource", (void*)&K_Zero},
		{"LockResource", (void*)&K_Zero},
		{"SizeofResource", (void*)&K_Zero},
		KERNEL_EXPORT(GetSystemInfo),
		KERNEL_EXPORT(GetProcessAffinityMask),
		KERNEL_EXPORT(GetVersionExA),
		KERNEL_EXPORT(GetUserNameA),
		KERNEL_EXPORT(SHGetFolderPathW),
		KERNEL_EXPORT(VirtualAlloc),
		KERNEL_EXPORT(GetProcessHeaps),
		KERNEL_EXPORT(HeapValidate),
		KERNEL_EXPORT(MultiByteToWideChar),
		KERNEL_EXPORT(OutputDebugStringA),
		KERNEL_EXPORT(OutputDebugStringW),
		KERNEL_EXPORT(RaiseException),
		KERNEL_EXPORT(IsDebuggerPresent),
		{"h_Fatal", (void*)&h_Fatal},
		KERNEL_EXPORT(CoInitialize),
		{"CoInitializeEx", (void*)&K_CoInitialize},
		KERNEL_EXPORT(CoUninitialize),
		KERNEL_EXPORT(CoCreateInstance),
	};
	EXPORTS(kernelSystem);
} // namespace

void FreeGameMemory()
{
	for (const auto& [memory, size] : g_regions)
	{
		munmap(memory, size);
	}
	g_regions.clear();
}
