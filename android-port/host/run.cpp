// The log, and starting the game.
#include "run.h"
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
int g_logFile = 1;
int g_gameThread;

namespace
{
	// The game's main thread.
	void* RunGame(void*)
	{
		g_gameThread = ThreadNumber();
		UseOwnStackForCrashes();
		RunGameConstructors();
		Log("constructors done");
		const int result = RunGameMain();
		Log("the game ended: %d", result);
		_exit(0);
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

void StartGame(const char* imagePath, const std::vector<std::string>& arguments)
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
	LoadGame(imagePath, (std::string(imagePath) + ".map").c_str());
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
}
