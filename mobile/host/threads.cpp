#include "threads.h"
#include "windows/kernel.h"
#include <algorithm>
#include <unistd.h>
#ifndef __APPLE__
#include <linux/futex.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#endif

namespace
{
	const i64 kNanosecondsPerSecond = 1000000000;

	timespec TimeOf(i64 nanoseconds)
	{
		return {time_t(nanoseconds / kNanosecondsPerSecond), long(nanoseconds % kNanosecondsPerSecond)};
	}
} // namespace

#ifdef __APPLE__

// Apple's own C++ library waits with these two. (os_sync_wait_on_address, which does the same, is there since iOS 17.4.)
extern "C" int __ulock_wait(u32 operation, void* at, u64 value, u32 microseconds);
extern "C" int __ulock_wake(u32 operation, void* at, u64 value);

namespace
{
	const u32 kCompareAndWait = 1, kWakeAll = 0x100;
} // namespace

int ThreadNumber()
{
	return int(pthread_mach_thread_np(pthread_self()));
}

void NameThread(const char* name)
{
	pthread_setname_np(name);
}

void SetThreadNice(int thread, int nice)
{
	const pthread_t its = pthread_from_mach_thread_np(mach_port_t(thread));
	int policy;
	sched_param setting;
	if (!its || pthread_getschedparam(its, &policy, &setting))
	{
		return;
	}
	const int kUsual = 31; // what a thread of iOS has by itself; more goes first
	setting.sched_priority =
		std::clamp(kUsual - nice, sched_get_priority_min(policy), sched_get_priority_max(policy));
	pthread_setschedparam(its, policy, &setting);
}

void SleepOnNumber(int* at, int value)
{
	__ulock_wait(kCompareAndWait, at, u32(value), 0);
}

void WakeOnNumber(int* at, int mostThreads)
{
	__ulock_wake(kCompareAndWait | (mostThreads > 1 ? kWakeAll : 0), at, 0);
}

void MakeCondition(pthread_cond_t& condition)
{
	pthread_cond_init(&condition, nullptr);
}

void WaitForCondition(pthread_cond_t& condition, pthread_mutex_t& lock, i64 until)
{
	const timespec left = TimeOf(std::max<i64>(until - NanosecondsNow(), 0));
	pthread_cond_timedwait_relative_np(&condition, &lock, &left);
}

#else

int ThreadNumber()
{
	return gettid();
}

void NameThread(const char* name)
{
	pthread_setname_np(pthread_self(), name);
}

void SetThreadNice(int thread, int nice)
{
	setpriority(PRIO_PROCESS, thread, nice);
}

void SleepOnNumber(int* at, int value)
{
	syscall(SYS_futex, at, FUTEX_WAIT_PRIVATE, value, 0, 0, 0);
}

void WakeOnNumber(int* at, int mostThreads)
{
	syscall(SYS_futex, at, FUTEX_WAKE_PRIVATE, mostThreads, 0, 0, 0);
}

void MakeCondition(pthread_cond_t& condition)
{
	pthread_condattr_t attributes;
	pthread_condattr_init(&attributes);
	pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC); // the clock of NanosecondsNow
	pthread_cond_init(&condition, &attributes);
	pthread_condattr_destroy(&attributes);
}

void WaitForCondition(pthread_cond_t& condition, pthread_mutex_t& lock, i64 until)
{
	const timespec time = TimeOf(until);
	pthread_cond_timedwait(&condition, &lock, &time);
}

#endif
