// What the files with the functions of kernel32 share (kernel_*.cpp): the objects behind the game's handles, waiting
// for them, the last error, and the clock.
#pragma once
#include "guest.h"
#include <ctime>
#include <memory>
#include <pthread.h>
#include <vector>

// An entry of a table for EXPORTS: the game's name for K_name.
#define KERNEL_EXPORT(name) {#name, (void*)&K_##name}

const Handle kInvalidHandle = ~Handle(0);
const u32 kFailed = 0xFFFFFFFF; // what a wait or a move in a file gives then

// Windows' error numbers, as far as they are given
enum ErrorCode : u32
{
	kNoError = 0,
	kErrorFileNotFound = 2,
	kErrorPathNotFound = 3,
	kErrorAccessDenied = 5,
	kErrorInvalidHandle = 6,
	kErrorNoMoreFiles = 18,
	kErrorFileExists = 80,
	kErrorInvalidParameter = 87,
	kErrorAlreadyExists = 183,
	kErrorVariableNotFound = 203,
};

extern thread_local u32 t_lastError;

i64 NanosecondsNow(); // of a clock that only goes forward

// ---- objects

struct Waiter; // a thread that waits (kernel_objects.cpp)

// What a handle stands for: every kind in one, each with the members it needs.
struct KernelObject
{
	enum Kind
	{
		kEvent,
		kSemaphore,
		kThread,
		kTimer,
		kFile,
		kFind
	};

	explicit KernelObject(Kind itsKind) : kind(itsKind) {}

	~KernelObject();

	const Kind kind;

	// What can be waited for: a wait succeeds when the count is above 0.
	std::vector<Waiter*> waiters;
	i32 count = 0;
	bool staysSet = false;   // an event or timer that a wait does not reset
	i64 due = 0, period = 0; // of a timer, in nanoseconds; due 0: it doesn't run

	// A file
	int file = -1;

	// A search in a folder: what was found, and how far it has been told
	std::string folder;
	std::vector<std::string> names;
	size_t nextName = 0;

	// A thread
	u32 (*entry)(void*) = nullptr; // the function in the game
	void* data = nullptr;          // and its argument
	int threadId = 0;              // the system's; 0 until it has started
	int priority = 0;              // as Windows counts them
	int nice = 0;                  // and as Android does
	u32 exitCode = 259;            // (it still runs)
};

typedef std::shared_ptr<KernelObject> ObjectRef;

// Everything about objects and handles is guarded by one lock.
class KernelLock
{
public:
	KernelLock();
	~KernelLock();
	KernelLock(const KernelLock&) = delete;
};

Handle AddHandle(const ObjectRef& object);
ObjectRef FindObject(Handle handle);       // or none
ObjectRef FindObjectLocked(Handle handle); // for who holds the lock already
void WakeWaiters(KernelObject& object);    // with the lock

extern thread_local ObjectRef t_thisThread;     // the object of the thread that runs, if the game made it
const Handle kCurrentThreadHandle = ~Handle(1); // that stands for it in every thread

int K_CloseHandle(Handle handle);

// ---- kernel_files.cpp

// Windows counts time in steps of 100 ns, from the year 1601.
u64 FileTime(time_t seconds, long nanoseconds);

// ---- host_path.cpp

// After a file was made in this folder of the player's: its list of names is read again.
void ForgetFolderOf(const std::string& path);
