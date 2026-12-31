#include "apple.h"
#include "launcher/run_logs.h"
#include "launcher/save_file.h"
#include "run.h"
#include <Metal/Metal.h>
#include <ctime>
#include <fcntl.h>
#include <os/proc.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>

namespace
{
	const char *const kLast = "run.log", *const kBefore = "run_before.log", *const kTest = "run_test.log";
	const char *const kMenu = "menu.log", *const kChipTest = "chip_test.txt";
	const char* const kTestMark = "SASRT_TEST="; // among the options of a device test
} // namespace

void RunLogs::LogTo(const char* name) const
{
	const int file = open(PathOf(name).c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0660);
	if (file >= 0)
	{
		const int before = g_logFile;
		g_logFile = file;
		dup2(file, STDOUT_FILENO);
		dup2(file, STDERR_FILENO);
		if (before > STDERR_FILENO)
		{
			close(before);
		}
	}
}

void RunLogs::BeginMenu() const
{
	LogTo(kMenu);
}

void RunLogs::BeginGame() const
{
	const std::string last = ReadFile(PathOf(kLast));
	if (!last.empty())
	{
		const bool wasTest = last.substr(0, 1 << 13).find(kTestMark) != std::string::npos;
		rename(PathOf(kLast).c_str(), PathOf(wasTest ? kTest : kBefore).c_str());
	}
	LogTo(kLast);
}

bool RunLogs::AreThere() const
{
	struct stat its;
	return !stat(PathOf(kLast).c_str(), &its) && its.st_size;
}

std::string RunLogs::WithTitle(const char* title, const char* name) const
{
	const std::string path = PathOf(name), text = ReadFile(path);
	struct stat its;
	if (text.empty() || stat(path.c_str(), &its))
	{
		return "";
	}
	char until[32];
	strftime(until, sizeof(until), "%Y-%m-%d %H:%M:%S", localtime(&its.st_mtime));
	return std::string("\n==== ") + title + ", until " + until + "\n" + text;
}

std::string RunLogs::Together(const std::string& version) const
{
	char device[256];
	snprintf(device, sizeof(device), "\n---- app %s, %s (%s), iOS %s, memory %llu MB, of it free for the app %zu MB\n",
		version.c_str(), NameOfDevice().c_str(), NameOfChip().c_str(), UIDevice.currentDevice.systemVersion.UTF8String,
		NSProcessInfo.processInfo.physicalMemory >> 20, os_proc_available_memory() >> 20);
	return WithTitle("the test of the graphics chip", kChipTest) +
		   WithTitle("the last device test before the last start", kTest) + WithTitle("the start before the last", kBefore) +
		   WithTitle("the start screen", kMenu) + WithTitle("the last start", kLast) + device;
}

std::string NameOfDevice()
{
	char name[64] = "";
	size_t size = sizeof(name) - 1;
	sysctlbyname("hw.machine", name, &size, nullptr, 0);
	return name;
}

std::string NameOfChip()
{
	return MTLCreateSystemDefaultDevice().name.UTF8String ?: "";
}
