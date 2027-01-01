// The log, and starting the game.
#include "run.h"
#include "next_game.h"
#include "image/loader.h"
#include "threads.h"
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

std::string g_gameFolder, g_saveFolder, g_commandLine;
#include <thread>

int g_logFile = 1;
int g_gameThread;

namespace
{
	std::function<void()> g_ended;

	// The game's main thread.
	void* RunGame(void*)
	{
		g_gameThread = ThreadNumber();
		UseOwnStackForCrashes();
		RunGameConstructors();
		Log("constructors done");
		const int result = RunGameMain();
		Log("the game ended: %d", result);
		EndGame(0);
	}

	void ClearAfterGame()
	{
		StopSound();
		StopMovie();
		if (!EndGameThreads())
		{
			Log("a thread of the game doesn't end: it can't start anew");
			_exit(0);
		}
		DropGameObjects();
		ForgetWindow();
		ForgetInput();
		ForgetOnline();
		FreeGameMemory();
		PutGameMemoryBack();
		Log("the game can start anew");
	}

	void MakeFolders()
	{
		const char* const save = getenv("SASRT_SAVE");
		g_saveFolder = save ? save : g_gameFolder + "/save";
		mkdir(g_saveFolder.c_str(), 0770);
		mkdir((g_saveFolder + "/../shaders").c_str(), 0770);
		setenv("SASRT_SAVE", g_saveFolder.c_str(), 1); // (the game's part of the port reads it: guest/src)
	}
} // namespace

double Seconds()
{
	static timespec start;
	timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if (!start.tv_sec)
	{
		start = now;
	}
	return double(now.tv_sec - start.tv_sec) + double(now.tv_nsec - start.tv_nsec) / 1e9;
}

void Log(const char* format, ...)
{
	char text[4096];
	va_list arguments;
	va_start(arguments, format);
	vsnprintf(text, sizeof text, format, arguments);
	va_end(arguments);
	char line[4200];
	const int length = snprintf(line, sizeof line, "%8.3f %5d  %s\n", Seconds(), ThreadNumber(), text);
	write(g_logFile, line, size_t(length));
}

void Fatal(const char* format, ...)
{
	char text[4096];
	va_list arguments;
	va_start(arguments, format);
	vsnprintf(text, sizeof text, format, arguments);
	va_end(arguments);
	Log("STOPPED: %s", text);
	raise(SIGTRAP); // gives the crash report, with the calls that led here
	_exit(3);
}

void EndGame(int code)
{
	if (!g_ended || code || ThreadNumber() != g_gameThread)
	{
		_exit(code);
	}
	pthread_exit(nullptr);
}

void StartGame(const char* imagePath, const std::vector<std::string>& arguments, const std::function<void()>& loaded,
	std::function<void()> ended)
{
	MakeFolders();
	g_commandLine = "sasrt";
	for (const std::string& argument : arguments)
	{
		g_commandLine += " " + argument;
	}
	chdir(g_gameFolder.c_str());
	ReportCrashes();
	signal(SIGPIPE, SIG_IGN);
	static bool s_isLoaded;
	if (!s_isLoaded)
	{
		s_isLoaded = true;
		MakeGameHeap();
		LoadGame(imagePath, (std::string(imagePath) + ".map").c_str());
		if (loaded)
		{
			loaded();
		}
		if (ended)
		{
			KeepGameMemory();
		}
	}
	g_ended = std::move(ended);
	const size_t kStack = 8 << 20;
	pthread_attr_t attributes;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, kStack);
	pthread_t thread;
	if (pthread_create(&thread, &attributes, RunGame, nullptr))
	{
		Fatal("no thread for the game");
	}
	pthread_attr_destroy(&attributes);
	if (g_ended)
	{
		std::thread(
			[thread]
			{
				pthread_join(thread, nullptr);
				ClearAfterGame();
				g_ended();
			})
			.detach();
	}
}
