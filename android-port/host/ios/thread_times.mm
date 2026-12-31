#include "thread_times.h"
#include "guest.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <mach/mach.h>
#include <map>
#include <pthread.h>
#include <string>
#include <vector>

namespace
{
	const double kLeastShown = 1; // percent of a core

	double SecondsOf(const time_value_t& time)
	{
		return time.seconds + time.microseconds / 1e6;
	}

	struct Busy
	{
		std::string name;
		double percent;
	};

	std::string NameOf(thread_t thread)
	{
		char name[64] = "";
		if (const pthread_t its = pthread_from_mach_thread_np(thread))
		{
			pthread_getname_np(its, name, sizeof(name));
		}
		return *name ? name : "thread " + std::to_string(thread);
	}

	std::vector<Busy> TakeTimes(double seconds)
	{
		static std::map<thread_t, double> s_before;
		std::map<thread_t, double> times;
		std::vector<Busy> all;
		thread_act_array_t threads;
		mach_msg_type_number_t count = 0;
		if (task_threads(mach_task_self(), &threads, &count) != KERN_SUCCESS)
		{
			return all;
		}
		for (mach_msg_type_number_t i = 0; i < count; ++i)
		{
			thread_basic_info_data_t info;
			mach_msg_type_number_t size = THREAD_BASIC_INFO_COUNT;
			if (thread_info(threads[i], THREAD_BASIC_INFO, thread_info_t(&info), &size) == KERN_SUCCESS)
			{
				const double time = SecondsOf(info.user_time) + SecondsOf(info.system_time);
				const auto before = s_before.find(threads[i]);
				times[threads[i]] = time;
				all.push_back({NameOf(threads[i]), (time - (before != s_before.end() ? before->second : 0)) / seconds * 100});
			}
			mach_port_deallocate(mach_task_self(), threads[i]);
		}
		vm_deallocate(mach_task_self(), vm_address_t(threads), count * sizeof(*threads));
		s_before = times;
		return all;
	}
} // namespace

void ReportThreadTimes(double seconds)
{
	static const bool s_isWanted = getenv("SASRT_THREADTIMES");
	if (!s_isWanted)
	{
		return;
	}
	std::vector<Busy> all = TakeTimes(seconds);
	std::sort(all.begin(), all.end(), [](const Busy& a, const Busy& b) { return a.percent > b.percent; });
	double sum = 0;
	std::string text;
	for (const Busy& busy : all)
	{
		sum += busy.percent;
		if (busy.percent >= kLeastShown)
		{
			char part[100];
			snprintf(part, sizeof(part), ", %s %.0f%%", busy.name.c_str(), busy.percent);
			text += part;
		}
	}
	Log("THREADS %.0f%% of a core together%s", sum, text.c_str());
}
