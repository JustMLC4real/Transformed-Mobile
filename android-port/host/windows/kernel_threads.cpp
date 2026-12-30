// Windows' threads, and the waiting that the game's critical sections do.
#include "kernel.h"
#include <algorithm>
#include <linux/futex.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace
{
	// The first function of every thread that the game starts. data: an ObjectRef of its own.
	void* RunThread(void* data)
	{
		ObjectRef thread = *static_cast<ObjectRef*>(data);
		delete static_cast<ObjectRef*>(data);
		t_thisThread = thread;
		{
			KernelLock lock;
			thread->threadId = gettid();
			if (thread->nice)
			{
				setpriority(PRIO_PROCESS, thread->threadId, thread->nice);
			}
		}

		const u32 exitCode = thread->entry(thread->data);
		{
			KernelLock lock;
			thread->exitCode = exitCode;
			thread->count = 1;
			WakeWaiters(*thread);
		}
		t_thisThread.reset();
		return nullptr;
	}

	// The number that the game asks for is Android's, which the thread itself has to tell.
	u32 WaitForThreadId(const KernelObject& thread)
	{
		const volatile int& threadId = thread.threadId;
		for (int i = 0; i < 2000 && !threadId; ++i)
		{
			usleep(100);
		}
		return thread.threadId;
	}

	Handle StartThread(size_t stack, u32 (*entry)(void*), void* data, u32* threadId)
	{
		const ObjectRef thread = std::make_shared<KernelObject>(KernelObject::kThread);
		thread->entry = entry;
		thread->data = data;
		const Handle handle = AddHandle(thread);
		// the game asks for as little as 16 KB: DXVK's calls run on these threads too
		const size_t kSmallestStack = 1 << 20;
		pthread_attr_t attributes;
		pthread_attr_init(&attributes);
		pthread_attr_setstacksize(&attributes, std::max(stack, kSmallestStack));
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		pthread_t started;
		ObjectRef* const forThread = new ObjectRef(thread);
		const int error = pthread_create(&started, &attributes, RunThread, forThread);
		pthread_attr_destroy(&attributes);
		if (error)
		{
			Log("no thread: %s", strerror(error));
			delete forThread;
			K_CloseHandle(handle);
			return 0;
		}
		if (threadId)
		{
			*threadId = WaitForThreadId(*thread);
		}
		return handle;
	}

	Handle K_CreateThread(void*, size_t stack, u32 (*entry)(void*), void* data, u32, u32* threadId)
	{
		return StartThread(stack, entry, data, threadId);
	}

	// The C library's: the same, with a size of 32 bits.
	Handle C_beginthreadex(void*, u32 stack, u32 (*entry)(void*), void* data, u32, u32* threadId)
	{
		return StartThread(stack, entry, data, threadId);
	}

	int K_GetExitCodeThread(Handle handle, u32* code)
	{
		const ObjectRef thread = FindObject(handle);
		if (!thread)
		{
			return 0;
		}
		*code = thread->exitCode;
		return 1;
	}

	// With Windows' priorities the highest goes first: -15 (idle), -2 to 2, 15 (time critical). With Android's nice
	// values the lowest does: -20 to 19.
	int NiceFor(i32 priority)
	{
		const int kIdle = -15, kTimeCritical = 15;
		if (priority <= kIdle)
		{
			return 15;
		}
		if (priority >= kTimeCritical)
		{
			return -12;
		}
		return -priority * 4;
	}

	int K_SetThreadPriority(Handle handle, i32 priority)
	{
		KernelLock lock;
		const ObjectRef thread = FindObjectLocked(handle);
		if (!thread)
		{
			return 1;
		}
		thread->priority = priority;
		thread->nice = NiceFor(priority);
		if (thread->threadId)
		{
			setpriority(PRIO_PROCESS, thread->threadId, thread->nice);
		}
		return 1;
	}

	int K_GetThreadPriority(Handle handle)
	{
		const ObjectRef thread = FindObject(handle);
		return thread ? thread->priority : 0;
	}

	u64 K_SetThreadAffinityMask(Handle, u64)
	{
		return 0xFF; // Android places the threads
	}

	Handle K_GetCurrentThread()
	{
		return kCurrentThreadHandle;
	}

	u32 K_GetCurrentThreadId()
	{
		static thread_local u32 threadId;
		if (!threadId)
		{
			threadId = u32(gettid());
		}
		return threadId;
	}

	int K_SwitchToThread()
	{
		sched_yield();
		return 1;
	}

	// The game's critical sections are compiled with the game (guest/src); only a thread that finds one taken comes
	// here.
	void h_FutexWait(int* at, i32 value)
	{
		syscall(SYS_futex, at, FUTEX_WAIT_PRIVATE, value, 0, 0, 0);
	}

	void h_FutexWake(int* at, i32 count)
	{
		syscall(SYS_futex, at, FUTEX_WAKE_PRIVATE, count, 0, 0, 0);
	}

	const Export kernelThreads[] = {
		KERNEL_EXPORT(CreateThread),
		{"_beginthreadex", (void*)&C_beginthreadex},
		KERNEL_EXPORT(GetExitCodeThread),
		KERNEL_EXPORT(SetThreadPriority),
		KERNEL_EXPORT(GetThreadPriority),
		KERNEL_EXPORT(SetThreadAffinityMask),
		KERNEL_EXPORT(GetCurrentThread),
		KERNEL_EXPORT(GetCurrentThreadId),
		KERNEL_EXPORT(SwitchToThread),
		{"h_FutexWait", (void*)&h_FutexWait},
		{"h_FutexWake", (void*)&h_FutexWake},
	};
	EXPORTS(kernelThreads);
} // namespace
