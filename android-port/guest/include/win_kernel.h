// kernel32: errors, time, threads and what they wait for, memory, files, modules, the machine. Part of windows.h.
#pragma once
#include "win_types.h"

typedef struct _SECURITY_ATTRIBUTES
{
	DWORD nLength;
	LPVOID lpSecurityDescriptor;
	BOOL bInheritHandle;
} SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

// ---- errors and messages for the programmer

#define ERROR_SUCCESS 0
#define NO_ERROR 0
#define ERROR_ALREADY_EXISTS 183
#define ERROR_NOT_FOUND 1168

#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_EXECUTION (-1)
#define EXCEPTION_CONTINUE_SEARCH 0
#define EXCEPTION_ACCESS_VIOLATION 0xC0000005u

#define _WRITE_ABORT_MSG 1
#define _CALL_REPORTFAULT 2
typedef void (*_invalid_parameter_handler)(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t);

extern "C"
{
	DWORD GetLastError();
	void OutputDebugStringA(LPCSTR);
	void OutputDebugStringW(LPCWSTR);
	BOOL IsDebuggerPresent();
	void RaiseException(DWORD, DWORD, DWORD, const ULONG_PTR*);

	// (of the C library)
	_invalid_parameter_handler _set_invalid_parameter_handler(_invalid_parameter_handler);
	unsigned int _set_abort_behavior(unsigned int, unsigned int);
	int _vscprintf(const char*, va_list);
}

// ---- time

typedef struct _FILETIME
{
	DWORD dwLowDateTime, dwHighDateTime;
} FILETIME, *LPFILETIME;

typedef struct _SYSTEMTIME
{
	WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;

extern "C"
{
	DWORD GetTickCount();
	ULONGLONG GetTickCount64();
	BOOL QueryPerformanceCounter(LARGE_INTEGER*);
	BOOL QueryPerformanceFrequency(LARGE_INTEGER*);
	void GetSystemTime(LPSYSTEMTIME);
	void GetLocalTime(LPSYSTEMTIME);
	void GetSystemTimeAsFileTime(LPFILETIME);
	void Sleep(DWORD);
}

// ---- processes and threads

#define INFINITE 0xFFFFFFFFu
#define CREATE_SUSPENDED 4
#define NORMAL_PRIORITY_CLASS 0x20
#define STILL_ACTIVE ((NTSTATUS)0x103)
#define THREAD_PRIORITY_LOWEST (-2)
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_HIGHEST 2
#define THREAD_PRIORITY_TIME_CRITICAL 15

typedef struct _STARTUPINFOA
{
	DWORD cb;
	LPSTR lpReserved, lpDesktop, lpTitle;
	DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
	WORD wShowWindow, cbReserved2;
	LPBYTE lpReserved2;
	HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOA, *LPSTARTUPINFOA;

typedef struct _PROCESS_INFORMATION
{
	HANDLE hProcess, hThread;
	DWORD dwProcessId, dwThreadId;
} PROCESS_INFORMATION, *LPPROCESS_INFORMATION;

extern "C"
{
	HANDLE GetCurrentProcess();
	BOOL GetProcessAffinityMask(HANDLE, PDWORD_PTR, PDWORD_PTR);
	BOOL CreateProcessA(LPCSTR, LPSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCSTR,
		LPSTARTUPINFOA, LPPROCESS_INFORMATION);
	void ExitProcess(UINT);

	HANDLE CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
	HANDLE GetCurrentThread();
	DWORD GetCurrentThreadId();
	DWORD ResumeThread(HANDLE);
	DWORD SuspendThread(HANDLE);
	BOOL SwitchToThread();
	BOOL GetExitCodeThread(HANDLE, LPDWORD);
	int GetThreadPriority(HANDLE);
	BOOL SetThreadPriority(HANDLE, int);
	DWORD_PTR SetThreadAffinityMask(HANDLE, DWORD_PTR);
	BOOL QueryThreadCycleTime(HANDLE, ULONGLONG*);
}

// ---- what threads wait for

#define WAIT_OBJECT_0 0u
#define WAIT_TIMEOUT 258u
#define TIMER_ALL_ACCESS 0x1F0003
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2

typedef struct _RTL_CRITICAL_SECTION
{
	PVOID DebugInfo;
	LONG LockCount, RecursionCount;
	HANDLE OwningThread, LockSemaphore;
	ULONG_PTR SpinCount;
} CRITICAL_SECTION, *LPCRITICAL_SECTION;

typedef struct _RTL_SRWLOCK
{
	PVOID Ptr;
} SRWLOCK, *PSRWLOCK;

extern "C"
{
	DWORD WaitForSingleObject(HANDLE, DWORD);
	DWORD WaitForMultipleObjects(DWORD, const HANDLE*, BOOL, DWORD);
	BOOL CloseHandle(HANDLE);

	HANDLE CreateEventA(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR);
	HANDLE CreateEventW(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCWSTR);
	BOOL SetEvent(HANDLE);
	BOOL ResetEvent(HANDLE);

	HANDLE CreateSemaphoreA(LPSECURITY_ATTRIBUTES, LONG, LONG, LPCSTR);
	BOOL ReleaseSemaphore(HANDLE, LONG, LPLONG);

	HANDLE CreateWaitableTimerA(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR);
	HANDLE CreateWaitableTimerExW(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
	BOOL SetWaitableTimer(HANDLE, const LARGE_INTEGER*, LONG, void*, LPVOID, BOOL);
	BOOL CancelWaitableTimer(HANDLE);

	// (guest/src/runtime/windows.cpp)
	void InitializeCriticalSection(LPCRITICAL_SECTION);
	void DeleteCriticalSection(LPCRITICAL_SECTION);
	void EnterCriticalSection(LPCRITICAL_SECTION);
	void LeaveCriticalSection(LPCRITICAL_SECTION);
	void AcquireSRWLockExclusive(PSRWLOCK);
	void ReleaseSRWLockExclusive(PSRWLOCK);
}

// ---- numbers that several threads change. guest/src/runtime/windows.cpp has five of these as ordinary functions too,
// for the files of the game that have them from its own SlInterlocked.h instead.

// clang-format off
#define SL_INTERLOCKED(Type, Suffix) \
	inline Type InterlockedIncrement##Suffix(volatile Type* at) { return __atomic_add_fetch(at, (Type)1, __ATOMIC_SEQ_CST); } \
	inline Type InterlockedDecrement##Suffix(volatile Type* at) { return __atomic_sub_fetch(at, (Type)1, __ATOMIC_SEQ_CST); } \
	inline Type InterlockedExchange##Suffix(volatile Type* at, Type value) { return __atomic_exchange_n(at, value, __ATOMIC_SEQ_CST); } \
	inline Type InterlockedExchangeAdd##Suffix(volatile Type* at, Type value) { return __atomic_fetch_add(at, value, __ATOMIC_SEQ_CST); } \
	inline Type InterlockedOr##Suffix(volatile Type* at, Type value) { return __atomic_fetch_or(at, value, __ATOMIC_SEQ_CST); } \
	inline Type InterlockedAnd##Suffix(volatile Type* at, Type value) { return __atomic_fetch_and(at, value, __ATOMIC_SEQ_CST); } \
	inline Type InterlockedCompareExchange##Suffix(volatile Type* at, Type value, Type expected) \
	{ \
		__atomic_compare_exchange_n(at, &expected, value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); \
		return expected; \
	}
// clang-format on
extern "C"
{
	SL_INTERLOCKED(int, )
	SL_INTERLOCKED(long long, 64)
}

#define _InterlockedIncrement InterlockedIncrement
#define _InterlockedDecrement InterlockedDecrement
#define _InterlockedExchange InterlockedExchange
#define _InterlockedExchangeAdd InterlockedExchangeAdd
#define _InterlockedCompareExchange InterlockedCompareExchange
#define _InterlockedOr InterlockedOr
#define _InterlockedAnd InterlockedAnd
#define MemoryBarrier() __atomic_thread_fence(__ATOMIC_SEQ_CST)
#ifdef __x86_64__ // (a simulator)
#define YieldProcessor() __asm__ volatile("pause")
#else
#define YieldProcessor() __asm__ volatile("yield")
#endif

// ---- memory

#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define PAGE_READWRITE 4

extern "C"
{
	LPVOID VirtualAlloc(LPVOID, SIZE_T, DWORD, DWORD);
	BOOL HeapValidate(HANDLE, DWORD, LPCVOID);
	DWORD GetProcessHeaps(DWORD, PHANDLE);
}

// ---- files

#define MAX_PATH 260
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define FILE_ATTRIBUTE_SYSTEM 4
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000
#define INVALID_FILE_ATTRIBUTES ((DWORD)(-1))
#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
#define INVALID_SET_FILE_POINTER ((DWORD)(-1))

typedef struct _OVERLAPPED* LPOVERLAPPED; // for reading in the background, which the game never does

typedef struct _WIN32_FIND_DATAA
{
	DWORD dwFileAttributes;
	FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
	DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
	CHAR cFileName[MAX_PATH];
	CHAR cAlternateFileName[14];
} WIN32_FIND_DATAA, *LPWIN32_FIND_DATAA;

enum FINDEX_INFO_LEVELS
{
	FindExInfoStandard,
	FindExInfoBasic
};

enum FINDEX_SEARCH_OPS
{
	FindExSearchNameMatch
};

extern "C"
{
	HANDLE CreateFileA(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
	BOOL ReadFile(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
	BOOL WriteFile(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
	BOOL FlushFileBuffers(HANDLE);
	DWORD SetFilePointer(HANDLE, LONG, PLONG, DWORD);
	BOOL SetFilePointerEx(HANDLE, LARGE_INTEGER, PLARGE_INTEGER, DWORD);
	BOOL SetEndOfFile(HANDLE);
	DWORD GetFileSize(HANDLE, LPDWORD);
	BOOL GetFileSizeEx(HANDLE, PLARGE_INTEGER);

	DWORD GetFileAttributesA(LPCSTR);
	BOOL DeleteFileA(LPCSTR);
	BOOL MoveFileA(LPCSTR, LPCSTR);
	BOOL CreateDirectoryA(LPCSTR, LPSECURITY_ATTRIBUTES);

	HANDLE FindFirstFileExA(LPCSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS, LPVOID, DWORD);
	BOOL FindNextFileA(HANDLE, LPWIN32_FIND_DATAA);
	BOOL FindClose(HANDLE);
}

// ---- modules, what is packed in them, and the command line

#define MAKEINTRESOURCEA(number) ((LPSTR)((ULONG_PTR)((WORD)(number))))
#define MAKEINTRESOURCEW(number) ((LPWSTR)((ULONG_PTR)((WORD)(number))))

extern "C"
{
	DWORD GetModuleFileNameA(HMODULE, LPSTR, DWORD);
	HMODULE GetModuleHandleA(LPCSTR);
	HMODULE GetModuleHandleW(LPCWSTR);
	HMODULE LoadLibraryA(LPCSTR);
	FARPROC GetProcAddress(HMODULE, LPCSTR);

	HRSRC FindResourceA(HMODULE, LPCSTR, LPCSTR);
	HGLOBAL LoadResource(HMODULE, HRSRC);
	LPVOID LockResource(HGLOBAL);
	DWORD SizeofResource(HMODULE, HRSRC);

	LPSTR GetCommandLineA();
	DWORD GetEnvironmentVariableA(LPCSTR, LPSTR, DWORD);
	DWORD GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD);
}

// ---- the machine, its user and languages

#define PF_MMX_INSTRUCTIONS_AVAILABLE 3
#define PF_XMMI_INSTRUCTIONS_AVAILABLE 6
#define PF_XMMI64_INSTRUCTIONS_AVAILABLE 10
#define CP_ACP 0

typedef struct _SYSTEM_INFO
{
	union
	{
		DWORD dwOemId;

		struct
		{
			WORD wProcessorArchitecture, wReserved;
		};
	};

	DWORD dwPageSize;
	LPVOID lpMinimumApplicationAddress, lpMaximumApplicationAddress;
	DWORD_PTR dwActiveProcessorMask;
	DWORD dwNumberOfProcessors, dwProcessorType, dwAllocationGranularity;
	WORD wProcessorLevel, wProcessorRevision;
} SYSTEM_INFO, *LPSYSTEM_INFO;

typedef struct _OSVERSIONINFOA
{
	DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
	CHAR szCSDVersion[128];
} OSVERSIONINFOA;

extern "C"
{
	void GetSystemInfo(LPSYSTEM_INFO);
	BOOL GetVersionExA(struct _OSVERSIONINFOA*);
	BOOL GetUserNameA(LPSTR, LPDWORD);
	int MultiByteToWideChar(UINT, DWORD, LPCSTR, int, LPWSTR, int);
	int WideCharToMultiByte(UINT, DWORD, LPCWSTR, int, LPSTR, int, LPCSTR, LPBOOL);
}

// the game only asks for sets of instructions that have a counterpart here (xmmintrin.h, emmintrin.h)
inline BOOL IsProcessorFeaturePresent(DWORD)
{
	return 1;
}
