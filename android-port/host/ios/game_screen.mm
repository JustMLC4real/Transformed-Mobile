#include "game_screen.h"
#include "chip/chip_test.h"
#include "processor_speed.h"
#include "run.h"
#include "thread_times.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mach/mach.h>
#include <mutex>
#include <os/proc.h>
#include <pthread.h>
#include <sstream>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace
{
	const double kLongAgo = -10; // in seconds since the start

	std::mutex g_lock; // guards the next two
	std::condition_variable g_changed;
	bool g_isInFront = true;
	double g_cameBackAt = kLongAgo;
	std::atomic<int> g_frames;

	// ---- what the game asks

	// Whether the app came back just now; told once. A race is paused then.
	int h_CameBack()
	{
		std::lock_guard<std::mutex> hold(g_lock);
		const double at = g_cameBackAt;
		g_cameBackAt = kLongAgo;
		return Seconds() - at < 2;
	}

	// iOS has no back key, and this app no device test yet.
	int h_No()
	{
		return 0;
	}

	const Export app[] = {
		{"h_CameBack", (void*)&h_CameBack},
		{"h_BackKey", (void*)&h_No},
		{"h_TestAfterUpdate", (void*)&h_No},
		{"h_TestHolds", (void*)&h_No},
		{"h_TestNewLevel", (void*)&h_No},
	};
	EXPORTS(app);

	// ---- starting

	// How many addresses are taken, used or not. An app has only so many: 3.4 GB on an iPhone with 3 GB of memory, by
	// what is known of iOS.
	size_t AddressesTaken()
	{
		task_vm_info_data_t info = {};
		mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
		task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count);
		return info.virtual_size;
	}

	// A thread that tells in the log how many frames there are, and how much more memory iOS lets the app have.
	void* ReportFrames(void*)
	{
		const int kSeconds = 5;
		u64 idleBefore = 0;
		for (int before = 0;;)
		{
			sleep(kSeconds);
			const int frames = g_frames;
			const u64 idle = g_gpuIdleTime ? g_gpuIdleTime() : 0; // microseconds
			const double busy = std::max(kSeconds * 1000 - double(idle - idleBefore) / 1000, 0.0);
			idleBefore = idle;
			Log("frames: %d (%.1f a second), the chip busy %.1f ms for each, %zu MB of memory left, %zu MB of "
				"addresses taken", frames, (frames - before) / double(kSeconds), busy / std::max(frames - before, 1),
				os_proc_available_memory() >> 20, AddressesTaken() >> 20);
			HostD3DReport(frames - before);
			ReportThreadTimes(kSeconds);
			ReportProcessorSpeed();
			before = frames;
		}
	}

	// NAME=value goes into the environment, -word to the game.
	std::vector<std::string> ReadOptions(const std::string& options)
	{
		std::vector<std::string> arguments;
		std::istringstream words(options);
		for (std::string word; words >> word;)
		{
			const size_t equals = word.find('=');
			if (word[0] == '-')
			{
				arguments.push_back(word);
			}
			else if (equals != std::string::npos)
			{
				setenv(word.substr(0, equals).c_str(), word.substr(equals + 1).c_str(), 1);
			}
		}
		return arguments;
	}
} // namespace

// ---- what the graphics and the sound ask

void HostFrameShown()
{
	++g_frames;
}

// The game's thread stops here while the app is away: iOS ends an app that draws then.
void HostFrameWait()
{
	std::unique_lock<std::mutex> hold(g_lock);
	if (g_isInFront)
	{
		return;
	}
	Log("away");
	g_changed.wait(hold, [] { return g_isInFront; });
	g_cameBackAt = Seconds();
	Log("back");
}

bool HostInFront()
{
	std::lock_guard<std::mutex> hold(g_lock);
	return g_isInFront;
}

bool HostWantsSmallPicture()
{
	return false;
}

void HostSmallPicture(const std::vector<u32>&, float) {}

void* HostVulkan()
{
	return nullptr; // the renderer finds MoltenVK itself
}

// ---- what the app tells

void SetGameWindow(void* metalLayer, int width, int height)
{
	g_window = static_cast<ANativeWindow*>(metalLayer);
	g_windowWidth = width;
	g_windowHeight = height;
}

void SetGameInFront(bool isInFront)
{
	{
		std::lock_guard<std::mutex> hold(g_lock);
		g_isInFront = isInFront;
	}
	g_changed.notify_all();
}

void StartGameScreen(const GameFolders& folders, const std::string& options)
{
	Seconds(); // the log counts from here
	g_gameFolder = folders.game;
	setenv("SASRT_SAVE", (folders.files + "/save").c_str(), 1);
	setenv("SASRT_LIBRARIES", folders.parts.c_str(), 1);
	Log("options: %s", options.c_str());
	std::vector<std::string> arguments = ReadOptions(options);
	if (std::find(arguments.begin(), arguments.end(), "-chiptest") != arguments.end())
	{
		g_saveFolder = folders.files + "/save"; // (the renderer keeps its files beside it)
		mkdir(g_saveFolder.c_str(), 0770);
		std::thread(TestChip, folders.documents + "/chip_test.txt").detach();
		return;
	}
	arguments.insert(arguments.begin(), "-touch");
	pthread_t thread;
	pthread_create(&thread, nullptr, ReportFrames, nullptr);
	StartProcessorSpeed();
	StartGame((folders.parts + "/game.dylib").c_str(), arguments);
}
