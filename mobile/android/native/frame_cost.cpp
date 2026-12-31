// Which threads make a frame, and how much each of them works.
#include "app/frame_cost.h"
#include "run.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

namespace
{
	const std::string kThreadsFolder = "/proc/self/task/";

	bool HasDxvkName(const char* thread)
	{
		const int file = open((kThreadsFolder + thread + "/comm").c_str(), O_RDONLY | O_CLOEXEC);
		if (file < 0)
		{
			return false;
		}
		char name[64] = {};
		read(file, name, sizeof name - 1);
		close(file);
		return !strncmp(name, "dxvk-cs", 7) || !strncmp(name, "dxvk-submit", 11);
	}
} // namespace

// The drawing thread, the game's main thread and DXVK's two.
std::vector<int32_t> WorkThreads()
{
	std::vector<int32_t> threads = {int32_t(gettid())};
	if (g_gameThread)
	{
		threads.push_back(g_gameThread);
	}
	if (DIR* const folder = opendir(kThreadsFolder.c_str()))
	{
		while (const dirent* const entry = readdir(folder))
		{
			if (HasDxvkName(entry->d_name))
			{
				threads.push_back(atoi(entry->d_name));
			}
		}
		closedir(folder);
	}
	return threads;
}

int64_t ThreadTime(int32_t thread)
{
	const clockid_t itsClock = clockid_t((~unsigned(thread) << 3) | 6); // Linux' number for a thread's processor time
	timespec used;
	return clock_gettime(itsClock, &used) ? 0 : int64_t(used.tv_sec) * 1000000000 + used.tv_nsec;
}
