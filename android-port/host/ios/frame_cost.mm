// Which threads make a frame, and how much each of them works (app/frame_cost.h, for the device's test): the drawing thread and
// the game's main thread.
#include "app/frame_cost.h"
#include "run.h"
#include "threads.h"
#include <mach/mach.h>

// (JustMTL has none of its own)
std::vector<int32_t> WorkThreads()
{
	std::vector<int32_t> threads = {int32_t(ThreadNumber())};
	if (g_gameThread)
	{
		threads.push_back(g_gameThread);
	}
	return threads;
}

int64_t ThreadTime(int32_t thread)
{
	thread_basic_info_data_t info;
	mach_msg_type_number_t size = THREAD_BASIC_INFO_COUNT;
	if (thread_info(thread_t(thread), THREAD_BASIC_INFO, thread_info_t(&info), &size) != KERN_SUCCESS)
	{
		return 0;
	}
	const auto nanoseconds = [](const time_value_t& time) { return (time.seconds * 1000000ll + time.microseconds) * 1000; };
	return nanoseconds(info.user_time) + nanoseconds(info.system_time);
}
