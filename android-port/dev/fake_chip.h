// What the graphics chips that aren't there have in common (fake_adreno.cpp, fake_xclipse.cpp, fake_mali.cpp): each
// takes the place of some functions of the C library, to answer a driver's calls to the kernel itself. It gives memory
// and says of all work at once that it is done; nothing is drawn. The game opens it before the driver (SASRT_CHIP).
//
//   FAKE_TALK=1             tells every call, and every file of the kernel that the driver looks for
//   FAKE_WHERE=<seconds>    tells after that time where each thread is
//   FAKE_COMMANDS=1         tells of each draw what the driver gave the chip, for dev/driver_states.py
//   FAKE_COMMANDS=2         and also all of the chip's registers, for dev/find_settings.py
#pragma once
#include "missing_instructions.h"
#include <cerrno>
#include <csignal>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <map>
#include <mutex>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <dirent.h>
#include <sys/syscall.h>
#include <linux/memfd.h>
#include <thread>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <vector>

namespace
{
	const int kPageBits = 12;

	std::mutex s_lock;

	struct Object
	{
		int memory; // a file in memory
		uint64_t size, address;
	};

	std::map<uint32_t, Object> s_objects;
	uint32_t s_lastObject;
	uint64_t s_nextAddress = 0x500000000;

	int MemoryFile(const char* name)
	{
		return int(syscall(__NR_memfd_create, name, MFD_CLOEXEC)); // (Android has a name for it since 11)
	}

	template <class Function>
	Function Real(const char* name)
	{
		static void* const s_library = dlopen("libc.so", RTLD_NOW);
		return reinterpret_cast<Function>(dlsym(s_library, name));
	}

	uint64_t Number(const char* name, uint64_t otherwise)
	{
		const char* const text = getenv(name);
		return text ? strtoull(text, nullptr, 0) : otherwise;
	}

	bool IsTalking()
	{
		static const bool s_isTalking = Number("FAKE_TALK", 0);
		return s_isTalking;
	}

	// In which library it is, and by whom that was called
	void TellPlace(void* context)
	{
		const mcontext_t& state = static_cast<ucontext_t*>(context)->uc_mcontext;
		uint64_t* frame = reinterpret_cast<uint64_t*>(state.regs[29]);
		uint64_t places[14] = {state.pc, state.regs[30]};
		size_t count = 2;
		for (; frame && count < 14 && frame[0] > uint64_t(frame); frame = reinterpret_cast<uint64_t*>(frame[0]))
		{
			places[count++] = frame[1];
		}
		for (size_t i = 0; i < count; ++i)
		{
			Dl_info of = {};
			dladdr(reinterpret_cast<void*>(places[i]), &of);
			fprintf(stderr, "chip:   %s + %#lx (%s)\n", of.dli_fname ? of.dli_fname : "?",
				places[i] - uint64_t(of.dli_fbase), of.dli_sname ? of.dli_sname : "");
		}
	}

	void TellCrash(int, siginfo_t* info, void* context)
	{
		fprintf(stderr, "chip: crash at address %p\n", info->si_addr);
		TellPlace(context);
		_exit(1);
	}

	void StandInFor(int signal, siginfo_t* info, void* context)
	{
		const uint64_t place = static_cast<ucontext_t*>(context)->uc_mcontext.pc;
		if (!missing::Replace(reinterpret_cast<uint32_t*>(place)))
		{
			fprintf(
				stderr, "chip: an instruction that this processor lacks: %#x\n", *reinterpret_cast<uint32_t*>(place));
			TellCrash(signal, info, context);
		}
	}

	void TellThread(int, siginfo_t*, void* context)
	{
		char name[16] = {};
		pthread_getname_np(pthread_self(), name, sizeof name);
		fprintf(stderr, "chip: thread %s is at\n", name);
		TellPlace(context);
	}

	void Handle(int signal, void (*handler)(int, siginfo_t*, void*))
	{
		struct sigaction action = {};
		action.sa_sigaction = handler;
		action.sa_flags = SA_SIGINFO | SA_RESTART;
		sigaction(signal, &action, nullptr);
	}

	void TellAllThreads(uint64_t seconds)
	{
		sleep(unsigned(seconds));
		DIR* const threads = opendir("/proc/self/task");
		while (const dirent* const thread = readdir(threads))
		{
			const int number = atoi(thread->d_name);
			if (number && number != gettid())
			{
				syscall(SYS_tgkill, getpid(), number, SIGUSR1);
				usleep(50000); // (one after the other)
			}
		}
		closedir(threads);
	}

	__attribute__((constructor)) void Begin()
	{
		Handle(SIGILL, StandInFor);
		if (IsTalking())
		{
			Handle(SIGSEGV, TellCrash);
			Handle(SIGABRT, TellCrash);
		}
		if (const uint64_t seconds = Number("FAKE_WHERE", 0))
		{
			Handle(SIGUSR1, TellThread);
			std::thread(TellAllThreads, seconds).detach();
		}
	}

	uint32_t MakeObject(uint64_t size, int memory = -1)
	{
		size = (size + (1 << kPageBits) - 1) >> kPageBits << kPageBits;
		if (memory < 0)
		{
			memory = MemoryFile("object");
			ftruncate(memory, off_t(size));
		}
		s_objects[++s_lastObject] = {memory, size, s_nextAddress};
		s_nextAddress += (size + 0xfffff) & ~uint64_t(0xfffff);
		return s_lastObject;
	}

	void FreeObject(uint32_t id)
	{
		const auto found = s_objects.find(id);
		if (found != s_objects.end())
		{
			close(found->second.memory);
			s_objects.erase(found);
		}
	}

	// Of a draw, with the width of its scissor: the words that hold its settings, in the way of that kind of chip.
	// dev/chip_readers.py knows what they mean.
	bool IsAskedForDraws()
	{
		static const bool s_isAsked = Number("FAKE_COMMANDS", 0);
		return s_isAsked;
	}

	void TellDraw(const char* kind, uint32_t width, const std::vector<uint32_t>& words)
	{
		std::string line = std::string("TOLD ") + kind + ' ' + std::to_string(width);
		for (const uint32_t word : words)
		{
			char text[12];
			snprintf(text, sizeof text, " %08x", word);
			line += text;
		}
		fprintf(stderr, "%s\n", line.c_str());
	}

	void TellRegisters(uint32_t width, const std::map<uint32_t, uint32_t>& registers)
	{
		if (Number("FAKE_COMMANDS", 0) < 2)
		{
			return;
		}
		std::string line = "REGISTERS " + std::to_string(width);
		for (const auto& [number, value] : registers)
		{
			line += ' ' + std::to_string(number) + '=' + std::to_string(value);
		}
		fprintf(stderr, "%s\n", line.c_str());
	}

	uint64_t Now()
	{
		timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		return uint64_t(now.tv_sec) * 1000000000 + uint64_t(now.tv_nsec);
	}

	template <class Field>
	Field& At(void* data, size_t offset)
	{
		return *reinterpret_cast<Field*>(static_cast<char*>(data) + offset);
	}

	// A file that says at once that there is something to read, which is how a fence says that it is reached
	int ReachedFence()
	{
		static const auto s_open = Real<int (*)(const char*, int, ...)>("open");
		return s_open("/dev/null", O_RDWR | O_CLOEXEC, 0);
	}

	// What the kernel answers about such a fence (sync_file.h), and about memory that is shared as a file (dma-buf.h).
	// False when it is about something else.
	bool AnswerOfFile(unsigned request, void* data)
	{
		enum
		{
			kOfFence = '>',
			kMerge = 3,
			kTell = 4,
			kOfMemory = 'b',
			kGiveFence = 2
		};

		const unsigned kind = _IOC_TYPE(request), number = _IOC_NR(request);
		if (kind == kOfFence && number == kMerge) // name, the other, the new one
		{
			At<int>(data, 36) = ReachedFence();
			return true;
		}
		if (kind == kOfFence && number == kTell) // name, reached or not, .., how many it is made of
		{
			At<int>(data, 32) = 1;
			At<uint32_t>(data, 40) = 0;
			return true;
		}
		if (kind == kOfMemory && number == kGiveFence)
		{
			At<int>(data, 4) = ReachedFence();
		}
		return kind == kOfMemory;
	}
} // namespace

// ---- in the place of Android's libdmabufheap: memory that is shared as a file

extern "C"
{
	void* CreateDmabufHeapBufferAllocator()
	{
		static int s_allocator;
		return &s_allocator;
	}

	int DmabufHeapAlloc(void*, const char*, size_t size, unsigned, size_t)
	{
		const int file = memfd_create("shared", MFD_CLOEXEC);
		ftruncate(file, off_t(size));
		return file;
	}

	int DmabufHeapAlloc2(void* allocator, const char* name, size_t size, unsigned flags, size_t alignment)
	{
		return DmabufHeapAlloc(allocator, name, size, flags, alignment);
	}
}
