#include "game_screen.h"
#include "app/device_test.h"
#include "app/frame_cost.h"
#include "app/play_watch.h"
#include "chip/chip_test.h"
#include "d3d9/scene_scale.h"
#include "files/mod_places.h"
#include "launcher/save_file.h"
#include "mods/mod_library.h"
#include "online/calls.h"
#include "player_program.h"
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

	std::mutex g_lock; // guards the next four
	std::condition_variable g_changed;
	bool g_isInFront = true;
	bool g_isPaused = false; // the device's test, by the player
	double g_cameBackAt = kLongAgo;
	std::atomic<int> g_frames;
	bool g_hasGame = false; // it runs

	// ---- what the game asks

	// Whether the app came back just now; told once. A race is paused then, but not that of the device's test, which has a pause of
	// its own (test_overlay.h).
	int h_CameBack()
	{
		std::lock_guard<std::mutex> hold(g_lock);
		const double at = g_cameBackAt;
		g_cameBackAt = kLongAgo;
		return Seconds() - at < 2 && !IsDeviceTest();
	}

	// iOS has no back key.
	int h_No()
	{
		return 0;
	}

	const Export app[] = {
		{"h_CameBack", (void*)&h_CameBack},
		{"h_BackKey", (void*)&h_No},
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

	// Begins as a copy of this one, when it isn't there yet.
	std::string FolderFrom(const std::string& folder, const std::string& save)
	{
		const std::string own = folder + "/" + SaveFile::kName;
		mkdir(folder.c_str(), 0770);
		const std::string data = access(own.c_str(), F_OK) ? ReadFile(save) : "";
		if (SaveFile::IsGood(data))
		{
			WriteFile(own, data);
		}
		return folder;
	}

	// The player's own saved game, or one that leaves it alone: for the device's test, with the saved game of a mod, and with
	// everything unlocked (from the player's own, for the volumes and times).
	std::string SaveFolder(const std::string& own)
	{
		if (getenv("SASRT_TEST"))
		{
			return own + "/save_test";
		}
		const char* const chosen = getenv("SASRT_MODS");
		const std::string mod = mods::FolderWithSave(g_gameFolder, chosen ? chosen : "");
		if (!mod.empty())
		{
			return FolderFrom(mods::SaveFolderOf(own, mod), g_gameFolder + "/mods/" + mod + "/" + files::kSaveOfMod);
		}
		if (!getenv("SART_UNLOCKALL"))
		{
			return own + "/save";
		}
		return FolderFrom(SaveFile::UnlockedFolder(own), SaveFile(own).Path());
	}

	void SetHasGame(bool has)
	{
		std::lock_guard<std::mutex> hold(g_lock);
		g_hasGame = has;
	}

	// NAME=value goes into the environment, instead of what the game before had; -word to the game.
	std::vector<std::string> ReadOptions(const std::string& options)
	{
		static std::vector<std::string> s_names;
		for (const std::string& name : s_names)
		{
			unsetenv(name.c_str());
		}
		s_names.clear();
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
				s_names.push_back(word.substr(0, equals));
				setenv(s_names.back().c_str(), word.substr(equals + 1).c_str(), 1);
			}
		}
		return arguments;
	}
} // namespace

// ---- what the graphics and the sound ask

void HostFrameShown()
{
	++g_frames;
	TestFrame();
	WatchFrame();
}

// The game's thread stops here while the app is away: iOS ends an app that draws then.
void HostFrameWait()
{
	std::unique_lock<std::mutex> hold(g_lock);
	g_changed.wait(hold, [] { return !g_isPaused; });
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
	return g_isInFront && g_hasGame;
}

bool HostWantsSmallPicture()
{
	return TestWantsPicture() || WatchWantsPicture();
}

void HostSmallPicture(const std::vector<u32>& pixels, float shape)
{
	IsDeviceTest() ? TestPicture(pixels, shape) : WatchPicture(pixels);
}

void TestEnds()
{
	AskGameToEnd();
}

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

int GameFrames()
{
	return g_frames;
}

void PauseDeviceTest(bool isPaused)
{
	PauseTest(isPaused);
	{
		std::lock_guard<std::mutex> hold(g_lock);
		g_isPaused = isPaused;
	}
	g_changed.notify_all();
}

void StopDeviceTest()
{
	AbandonTest();
	PauseDeviceTest(false);
	AskGameToEnd();
}

void AskGameToEnd()
{
	const u32 kClose = 0x10; // WM_CLOSE
	HostPostMessage(kClose, 0, 0);
}

bool HasRoomForGame()
{
	static const size_t kNeeded = size_t(1200) << 20; // in a race, with the highest level's textures
	return os_proc_available_memory() > kNeeded;
}

void SetGameInFront(bool isInFront)
{
	{
		std::lock_guard<std::mutex> hold(g_lock);
		g_isInFront = isInFront;
	}
	g_changed.notify_all();
}

void StartGameScreen(const GameFolders& folders, const std::string& options, std::function<void()> ended)
{
	Seconds(); // the log counts from here
	g_gameFolder = folders.game;
	setenv("SASRT_LIBRARIES", folders.parts.c_str(), 1);
	Log("options: %s", WithoutServer(options).c_str());
	std::vector<std::string> arguments = ReadOptions(options);
	const std::string save = SaveFolder(folders.files);
	setenv("SASRT_SAVE", save.c_str(), 1);
	Log("progress: %s", save.substr(save.rfind('/') + 1).c_str());
	if (std::find(arguments.begin(), arguments.end(), "-chiptest") != arguments.end())
	{
		g_saveFolder = folders.files + "/save"; // (the renderer keeps its files beside it)
		mkdir(g_saveFolder.c_str(), 0770);
		std::thread(TestChip, folders.documents + "/chip_test.txt").detach();
		return;
	}
	arguments.insert(arguments.begin(), "-touch");
	const char* const scene = getenv("SASRT_SCENE");
	SetSceneScale(scene ? atoi(scene) : 100);
	ForgetTest();
	SetHasGame(true);
	static const bool s_isReporting = []
	{
		pthread_t thread;
		return pthread_create(&thread, nullptr, ReportFrames, nullptr) == 0;
	}();
	if (!s_isReporting)
	{
		Log("no thread to tell the frames");
	}
	StartProcessorSpeed();
	StartGame((folders.parts + "/game.dylib").c_str(), arguments, [game = folders.game] { PutStretchesBack(game); },
		[ended]
		{
			SetHasGame(false);
			ended();
		});
}
