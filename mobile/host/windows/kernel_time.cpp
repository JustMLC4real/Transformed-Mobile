// Windows' clocks and calendar, and Sleep.
#include "kernel.h"
#include <sched.h>

namespace
{
	const i64 kNanosecondsPerSecond = 1000000000, kNanosecondsPerMillisecond = 1000000;

	// SYSTEMTIME
	struct CalendarTime
	{
		u16 year, month, weekday, day, hour, minute, second, millisecond;
	};

	void K_Sleep(u32 milliseconds)
	{
		if (!milliseconds)
		{
			sched_yield();
			return;
		}
		const timespec time = {time_t(milliseconds / 1000), long(milliseconds % 1000) * kNanosecondsPerMillisecond};
		nanosleep(&time, nullptr);
	}

	u32 K_GetTickCount()
	{
		return u32(NanosecondsNow() / kNanosecondsPerMillisecond);
	}

	u64 K_GetTickCount64()
	{
		return NanosecondsNow() / kNanosecondsPerMillisecond;
	}

	// It counts in steps of 100 ns, as on most PCs.
	int K_QueryPerformanceCounter(i64* count)
	{
		*count = NanosecondsNow() / 100;
		return 1;
	}

	int K_QueryPerformanceFrequency(i64* countsPerSecond)
	{
		*countsPerSecond = 10000000;
		return 1;
	}

	// (On Windows the processor's own cycles: here the nanoseconds that this thread had a processor.)
	int K_QueryThreadCycleTime(Handle, u64* out)
	{
		timespec used;
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &used);
		*out = u64(used.tv_sec) * kNanosecondsPerSecond + used.tv_nsec;
		return 1;
	}

	CalendarTime TimeNow(tm* (*convert)(const time_t*, tm*))
	{
		timespec now;
		clock_gettime(CLOCK_REALTIME, &now);
		tm time;
		convert(&now.tv_sec, &time);
		return {u16(time.tm_year + 1900), u16(time.tm_mon + 1), u16(time.tm_wday), u16(time.tm_mday), u16(time.tm_hour),
			u16(time.tm_min), u16(time.tm_sec), u16(now.tv_nsec / kNanosecondsPerMillisecond)};
	}

	void K_GetSystemTime(CalendarTime* out)
	{
		*out = TimeNow(gmtime_r);
	}

	void K_GetLocalTime(CalendarTime* out)
	{
		*out = TimeNow(localtime_r);
	}

	void K_GetSystemTimeAsFileTime(void* out)
	{
		timespec now;
		clock_gettime(CLOCK_REALTIME, &now);
		const u64 time = FileTime(now.tv_sec, now.tv_nsec);
		memcpy(out, &time, sizeof time); // (the game has it as two halves, not placed for a u64)
	}

	u32 K_timeBeginPeriod(u32)
	{
		return 0;
	}

	const Export kernelTime[] = {
		KERNEL_EXPORT(Sleep),
		KERNEL_EXPORT(GetTickCount),
		KERNEL_EXPORT(GetTickCount64),
		KERNEL_EXPORT(QueryPerformanceCounter),
		KERNEL_EXPORT(QueryPerformanceFrequency),
		KERNEL_EXPORT(QueryThreadCycleTime),
		KERNEL_EXPORT(GetSystemTime),
		KERNEL_EXPORT(GetLocalTime),
		KERNEL_EXPORT(GetSystemTimeAsFileTime),
		KERNEL_EXPORT(timeBeginPeriod),
	};
	EXPORTS(kernelTime);
} // namespace

i64 NanosecondsNow()
{
	timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return i64(now.tv_sec) * kNanosecondsPerSecond + now.tv_nsec;
}

u64 FileTime(time_t seconds, long nanoseconds)
{
	const u64 kSecondsFrom1601To1970 = 11644473600ull;
	return (u64(seconds) + kSecondsFrom1601To1970) * 10000000 + nanoseconds / 100;
}
