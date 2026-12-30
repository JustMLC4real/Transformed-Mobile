// The functions of Windows that need nothing of the host, or only its waiting: compiled with the game, so that a call
// to them doesn't leave it.
#include <windows.h>

// ---- the host's part (host/windows/kernel_threads.cpp, host/windows/kernel_system.cpp)

extern "C"
{
	void h_FutexWait(int* at, int value); // sleeps while the number is this value
	void h_FutexWake(int* at, int count);
	void h_Fatal(const char* text); // stops the game, with this text in the log
}

extern "C"
{
	// ---- numbers that several threads change, for the files of the game that have them from its own SlInterlocked.h.
	// (In windows.h they are inline functions. This file includes that, so here they need another name, and theirs only
	// for the linker.)
#ifdef __APPLE__ // (its linker puts a _ before each name of C)
#define LINKER_NAME(name) __asm("_" name)
#else
#define LINKER_NAME(name) __asm(name)
#endif

	LONG rt_Increment(volatile LONG* at) LINKER_NAME("InterlockedIncrement");

	LONG rt_Increment(volatile LONG* at)
	{
		return __atomic_add_fetch(at, 1, __ATOMIC_SEQ_CST);
	}

	LONG rt_Decrement(volatile LONG* at) LINKER_NAME("InterlockedDecrement");

	LONG rt_Decrement(volatile LONG* at)
	{
		return __atomic_sub_fetch(at, 1, __ATOMIC_SEQ_CST);
	}

	LONG rt_Exchange(volatile LONG* at, LONG value) LINKER_NAME("InterlockedExchange");

	LONG rt_Exchange(volatile LONG* at, LONG value)
	{
		return __atomic_exchange_n(at, value, __ATOMIC_SEQ_CST);
	}

	LONG rt_ExchangeAdd(volatile LONG* at, LONG value) LINKER_NAME("InterlockedExchangeAdd");

	LONG rt_ExchangeAdd(volatile LONG* at, LONG value)
	{
		return __atomic_fetch_add(at, value, __ATOMIC_SEQ_CST);
	}

	LONG rt_CompareExchange(volatile LONG* at, LONG value, LONG expected) LINKER_NAME("InterlockedCompareExchange");

	LONG rt_CompareExchange(volatile LONG* at, LONG value, LONG expected)
	{
		__atomic_compare_exchange_n(at, &expected, value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
		return expected;
	}

	// ---- locks: a number that a thread can sleep on (a futex). A free one is 0, as Windows' SRWLOCK is.

	const int kFree = 0, kHeld = 1, kHeldWithWaiters = 2;

	static void Lock(int* lock)
	{
		// most are held for a moment only: tried for a while before the thread goes to sleep
		for (int i = 0; i < 200; ++i)
		{
			int found = kFree;
			if (__atomic_compare_exchange_n(lock, &found, kHeld, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			{
				return;
			}
			__builtin_arm_yield();
		}
		while (__atomic_exchange_n(lock, kHeldWithWaiters, __ATOMIC_ACQUIRE) != kFree)
		{
			h_FutexWait(lock, kHeldWithWaiters);
		}
	}

	static void Unlock(int* lock)
	{
		if (__atomic_exchange_n(lock, kFree, __ATOMIC_RELEASE) == kHeldWithWaiters)
		{
			h_FutexWake(lock, 1);
		}
	}

	void AcquireSRWLockExclusive(SRWLOCK* lock)
	{
		Lock((int*)&lock->Ptr);
	}

	void ReleaseSRWLockExclusive(SRWLOCK* lock)
	{
		Unlock((int*)&lock->Ptr);
	}

	// ---- critical sections: LockCount is the lock

	void InitializeCriticalSection(CRITICAL_SECTION* section)
	{
		section->DebugInfo = 0;
		section->LockCount = kFree;
		section->RecursionCount = 0;
		section->OwningThread = 0;
		section->LockSemaphore = 0;
		section->SpinCount = 0;
	}

	void DeleteCriticalSection(CRITICAL_SECTION*) {}

	void EnterCriticalSection(CRITICAL_SECTION* section)
	{
		const HANDLE self = (HANDLE)(uintptr_t)GetCurrentThreadId();
		if (__atomic_load_n(&section->OwningThread, __ATOMIC_RELAXED) == self)
		{
			++section->RecursionCount;
			return;
		}

		Lock((int*)&section->LockCount);
		__atomic_store_n(&section->OwningThread, self, __ATOMIC_RELAXED);
		section->RecursionCount = 1;
	}

	void LeaveCriticalSection(CRITICAL_SECTION* section)
	{
		if (--section->RecursionCount > 0)
		{
			return;
		}
		__atomic_store_n(&section->OwningThread, (HANDLE)0, __ATOMIC_RELAXED);
		Unlock((int*)&section->LockCount);
	}

	// ---- small ones

	// Puts one backslash between the two. path has room for MAX_PATH characters.
	BOOL PathAppendW(LPWSTR path, LPCWSTR more)
	{
		size_t length = wcslen(path);
		while (length && path[length - 1] == '\\')
		{
			--length;
		}
		path[length++] = '\\';
		while (*more == '\\')
		{
			++more;
		}
		while (*more && length + 1 < MAX_PATH)
		{
			path[length++] = *more++;
		}
		path[length] = 0;
		return TRUE;
	}

	HRESULT PropVariantClear(void*)
	{
		return S_OK;
	}

	unsigned int _set_abort_behavior(unsigned int, unsigned int)
	{
		return 0;
	}

	_invalid_parameter_handler _set_invalid_parameter_handler(_invalid_parameter_handler)
	{
		return 0;
	}

	// ---- what the compiler itself calls

	// What has to be done at the end of the program: nothing, as the host ends the process at once. (Doing it would
	// take things away from threads that still run.)
	int __cxa_atexit(void (*)(void*), void*, void*)
	{
		return 0;
	}
}
