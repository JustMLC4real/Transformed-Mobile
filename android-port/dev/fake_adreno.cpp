// A graphics chip that isn't there: /dev/kgsl-3d0, the kernel's side of an Adreno, for a driver that runs on a device
// without one. It gives memory and says of all work at once that it is done; nothing is drawn. So this shows whether a
// driver such as Turnip starts the game on a certain chip, has what the game needs and takes all its programs, and
// nothing about the picture. The game opens it before the driver (SASRT_CHIP).
//
//   FAKE_CHIP=<number>     KGSL's chip id, such as 0x43050a01 for an Adreno 740
//   FAKE_GMEM=<bytes>      its own memory, 1 MB without it
//   FAKE_MICROCODE=<number> the version of what runs on the chip itself; Qualcomm's driver wants one that fits
//   FAKE_TALK=1            tells every call, and every file of the kernel that the driver looks for
//
// The calls and their structures are those of the kernel's msm_kgsl.h.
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
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

namespace
{
	const char* const kDevice = "/dev/kgsl-3d0";
	const int kPageBits = 12;

	std::mutex s_lock;
	int s_device = -1; // the number of the file that the driver thinks is the chip

	struct Object
	{
		int memory; // a file in memory
		uint64_t size, address;
	};

	std::map<uint32_t, Object> s_objects;
	uint32_t s_lastObject;
	uint64_t s_nextAddress = 0x500000000;
	uint32_t s_lastWork, s_lastContext, s_lastSource;

	// A page in which the kernel tells of each context how far its work is: Qualcomm's own driver looks there.
	const uint32_t kProgress = 0xfc041; // its place, in pages
	const size_t kProgressSize = 0x8000, kProgressOfOne = 40;
	char* s_progress;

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

	// Tells in which library it went wrong, and by whom that was called.
	void TellCrash(int, siginfo_t* info, void* context)
	{
		const mcontext_t& state = static_cast<ucontext_t*>(context)->uc_mcontext;
		fprintf(stderr, "chip: crash at address %p\n", info->si_addr);
		uint64_t* frame = reinterpret_cast<uint64_t*>(state.regs[29]);
		uint64_t places[12] = {state.pc, state.regs[30]};
		size_t count = 2;
		for (; frame && count < 12 && frame[0] > uint64_t(frame); frame = reinterpret_cast<uint64_t*>(frame[0]))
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
		_exit(1);
	}

	__attribute__((constructor)) void Begin()
	{
		if (IsTalking())
		{
			struct sigaction action = {};
			action.sa_sigaction = TellCrash;
			action.sa_flags = SA_SIGINFO;
			sigaction(SIGSEGV, &action, nullptr);
			sigaction(SIGABRT, &action, nullptr);
		}
	}

	uint32_t MakeObject(uint64_t size, int memory = -1)
	{
		size = (size + (1 << kPageBits) - 1) >> kPageBits << kPageBits;
		if (memory < 0)
		{
			memory = memfd_create("object", MFD_CLOEXEC);
			ftruncate(memory, off_t(size));
		}
		s_objects[++s_lastObject] = {memory, size, s_nextAddress};
		s_nextAddress += (size + 0xfffff) & ~uint64_t(0xfffff);
		return s_lastObject;
	}

	uint64_t PlaceOfProgress()
	{
		if (!s_progress)
		{
			const int memory = memfd_create("progress", MFD_CLOEXEC);
			ftruncate(memory, off_t(kProgressSize));
			s_objects[kProgress] = {memory, kProgressSize, uint64_t(kProgress) << kPageBits};
			static const auto s_map = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
			s_progress =
				static_cast<char*>(s_map(nullptr, kProgressSize, PROT_READ | PROT_WRITE, MAP_SHARED, memory, 0));
		}
		return uint64_t(kProgress) << kPageBits;
	}

	// All work of the context is done as soon as it is given.
	uint32_t Work(uint32_t context)
	{
		++s_lastWork;
		if (s_progress && (context + 1) * kProgressOfOne <= kProgressSize)
		{
			uint32_t* const progress = reinterpret_cast<uint32_t*>(s_progress + context * kProgressOfOne);
			progress[0] = progress[2] = s_lastWork; // (begun, and done)
		}
		return s_lastWork;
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

	// ---- the calls, by their number

	struct Property
	{
		uint32_t type;
		void* value;
		size_t size;
	};

	int GetProperty(const Property& asked)
	{
		enum
		{
			kDeviceInfo = 1,
			kProgressPage = 2,
			kResets = 9,
			kGmemAddress = 0x13,
			kMicrocode = 0x15,
			kHighestBankBit = 0x17,
			kAddressBits = 0x18,
			kLeastAccess = 0x1a,
			kPacking = 0x1b,
			kModel = 0x28,
			kAddresses = 0x2c
		};

		struct
		{
			uint32_t device, chip, hasMmu;
			uint64_t gmemAddress;
			uint32_t revision;
			size_t gmem;
		} info = {1, uint32_t(Number("FAKE_CHIP", 0x43050a01)), 1, 0, 0, Number("FAKE_GMEM", 1 << 20)};

		const uint32_t generation = info.chip >> 24;
		uint64_t value;
		switch (asked.type)
		{
		case kDeviceInfo:
			memcpy(asked.value, &info, asked.size < sizeof info ? asked.size : sizeof info);
			return 0;
		case kProgressPage:
		{
			const struct
			{
				uint64_t address, size;
				uint32_t flags;
			} progress = {PlaceOfProgress(), kProgressSize, 0x204};

			memcpy(asked.value, &progress, asked.size < sizeof progress ? asked.size : sizeof progress);
			return 0;
		}
		case kModel:
			snprintf(static_cast<char*>(asked.value), asked.size, "Adreno%u%u%uv%u", info.chip >> 24,
				info.chip >> 16 & 255, info.chip >> 8 & 255, (info.chip & 255) + 1);
			return 0;
		case kMicrocode:
			value = Number("FAKE_MICROCODE", 0x16ee176);
			break;
		case kAddressBits:
			value = 48;
			break;
		case kLeastAccess:
			value = 32;
			break;
		case kResets:
			value = 0;
			break;
		case kGmemAddress:
			value = 0;
			break;
		case kHighestBankBit:
			value = generation == 6 ? 14 : 16;
			break;
		case kPacking:
			value = generation == 6 ? 3 : 4;
			break;
		case kAddresses:
			value = 0x4000000000;
			break;
		default:
			// (Older kernels don't know all either, so a driver can do without)
			if (IsTalking())
			{
				fprintf(stderr, "chip: property %#x of %zu bytes is not known\n", asked.type, asked.size);
			}
			errno = EINVAL;
			return -1;
		}
		memcpy(asked.value, &value, asked.size < sizeof value ? asked.size : sizeof value);
		return 0;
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

	// ---- counters that work and the processor wait for and raise

	struct Reached
	{
		uint64_t value;
		uint32_t timeline, none;
	};

	std::map<uint32_t, uint64_t> s_timelines;

	void Raise(const Reached* reached, uint32_t count)
	{
		for (uint32_t i = 0; i < count; ++i)
		{
			uint64_t& value = s_timelines[reached[i].timeline];
			value = value > reached[i].value ? value : reached[i].value;
		}
	}

	// Of work that isn't for the chip itself: what it raises.
	void RaiseByWork(const void* commands, uint32_t count)
	{
		const uint32_t kRaise = 2;

		struct Command
		{
			uint64_t data, size;
			uint32_t type, none;
		};

		for (uint32_t i = 0; i < count; ++i)
		{
			const Command& command = static_cast<const Command*>(commands)[i];
			if (command.type == kRaise)
			{
				void* const what = reinterpret_cast<void*>(command.data);
				Raise(reinterpret_cast<const Reached*>(At<uint64_t>(what, 0)), At<uint32_t>(what, 8));
			}
		}
	}

	bool AreReached(const Reached* reached, uint32_t count, bool isAnyEnough)
	{
		uint32_t done = 0;
		for (uint32_t i = 0; i < count; ++i)
		{
			done += s_timelines[reached[i].timeline] >= reached[i].value;
		}
		return done == count || (isAnyEnough && done > 0);
	}

	// A file that says at once that there is something to read, which is how a fence says that it is reached
	int ReachedFence()
	{
		static const auto s_open = Real<int (*)(const char*, int, ...)>("open");
		return s_open("/dev/null", O_RDWR | O_CLOEXEC, 0);
	}

	// For some timelines: seconds, nanoseconds, which, how many, whether one is enough. Another thread raises them.
	int WaitFor(void* data)
	{
		const useconds_t kStep = 100;
		const uint64_t end = Now() + At<uint64_t>(data, 0) * 1000000000 + At<uint64_t>(data, 8);
		const auto* const reached = reinterpret_cast<const Reached*>(At<uint64_t>(data, 16));
		for (;;)
		{
			{
				std::lock_guard<std::mutex> hold(s_lock);
				if (AreReached(reached, At<uint32_t>(data, 24), At<uint32_t>(data, 28) & 2))
				{
					return 0;
				}
			}
			if (Now() >= end)
			{
				errno = ETIMEDOUT;
				return -1;
			}
			usleep(kStep);
		}
	}

	int Answer(unsigned number, void* data)
	{
		const unsigned kWait = 0x59;
		if (number == kWait)
		{
			return WaitFor(data);
		}
		std::lock_guard<std::mutex> hold(s_lock);
		if (IsTalking())
		{
			const uint32_t* const words = static_cast<const uint32_t*>(data);
			fprintf(stderr, "chip: call %#x (%#x %#x %#x %#x)\n", number, words[0], words[1], words[2], words[3]);
		}
		switch (number)
		{
		case 0x02:
			return GetProperty(*static_cast<const Property*>(data));
		case 0x07: // wait until work is done
		case 0x14: // a context is no longer needed
		case 0x3c: // the processor's cache
		case 0x49:
		case 0x56: // one object in the place of a part of another
			return 0;
		case 0x13: // a context
			At<uint32_t>(data, 4) = ++s_lastContext;
			return 0;
		case 0x32: // a wish
		case 0x41: // a source of fences is no longer needed
		case 0x43: // a fence is reached
			return 0;
		case 0x33: // a fence for work: kind, work, context, where the file goes. Always reached, as the others.
			*reinterpret_cast<int*>(At<uint64_t>(data, 16)) = ReachedFence();
			return 0;
		case 0x40: // a source of fences
			At<uint32_t>(data, 0) = ++s_lastSource;
			return 0;
		case 0x42: // a fence: source, file. This one is always reached.
			At<int>(data, 4) = ReachedFence();
			return 0;
		case 0x16: // the last work that is done
			At<uint32_t>(data, 8) = s_lastWork;
			return 0;
		case 0x34: // memory: id, flags, size, size, address
		{
			const uint32_t id = MakeObject(At<uint64_t>(data, 8));
			At<uint32_t>(data, 0) = id;
			At<uint64_t>(data, 16) = s_objects[id].size;
			At<uint64_t>(data, 24) = s_objects[id].address;
			return 0;
		}
		case 0x35:
			FreeObject(At<uint32_t>(data, 0));
			return 0;
		case 0x45: // the same in a newer way: size, flags, size, size, id
		{
			const uint32_t id = MakeObject(At<uint64_t>(data, 0));
			At<uint64_t>(data, 16) = At<uint64_t>(data, 24) = s_objects[id].size;
			At<uint32_t>(data, 32) = id;
			return 0;
		}
		case 0x46:
			FreeObject(At<uint32_t>(data, 16));
			return 0;
		case 0x47: // about an object: address, flags, size, size, address, id
		{
			const auto found = s_objects.find(At<uint32_t>(data, 40));
			if (found == s_objects.end())
			{
				errno = EINVAL;
				return -1;
			}
			At<uint64_t>(data, 0) = found->second.address;
			At<uint64_t>(data, 16) = At<uint64_t>(data, 24) = found->second.size;
			return 0;
		}
		case 0x48: // memory of another: what it is, .., flags, kind, id
		{
			const int memory = *reinterpret_cast<const int*>(At<uint64_t>(data, 0));
			const off_t size = lseek(memory, 0, SEEK_END);
			At<uint32_t>(data, 28) = MakeObject(size > 0 ? uint64_t(size) : 1, dup(memory));
			return 0;
		}
		case 0x4a: // work
			At<uint32_t>(data, 60) = Work(At<uint32_t>(data, 56));
			return 0;
		case 0x57:
			RaiseByWork(reinterpret_cast<const void*>(At<uint64_t>(data, 8)), At<uint32_t>(data, 20));
			At<uint32_t>(data, 44) = Work(At<uint32_t>(data, 40));
			return 0;
		case 0x38: // a counter of the chip: none
			return 0;
		case 0x58: // a timeline: value, id
			At<uint32_t>(data, 8) = ++s_lastSource;
			s_timelines[s_lastSource] = At<uint64_t>(data, 0);
			return 0;
		case 0x5a:
			At<uint64_t>(data, 0) = s_timelines[At<uint32_t>(data, 8)];
			return 0;
		case 0x5b:
			Raise(reinterpret_cast<const Reached*>(At<uint64_t>(data, 0)), At<uint32_t>(data, 8));
			return 0;
		case 0x5c: // a fence of one: always reached
			At<int>(data, 12) = ReachedFence();
			return 0;
		case 0x5d:
			s_timelines.erase(At<uint32_t>(data, 0));
			return 0;
		case 0x60: // the time by several clocks
			for (uint32_t i = 0; i < At<uint32_t>(data, 24); ++i)
			{
				reinterpret_cast<uint64_t*>(At<uint64_t>(data, 8))[i] = Now();
			}
			At<uint64_t>(data, 16) = 0;
			return 0;
		default:
			fprintf(stderr, "FAKE CHIP: call %#x is not known\n", number);
			errno = EINVAL;
			return -1;
		}
	}

	int Open(const char* path, int flags, mode_t mode)
	{
		static const auto s_real = Real<int (*)(const char*, int, ...)>("open");
		if (IsTalking() && (strncmp(path, "/dev/", 5) == 0 || strncmp(path, "/sys/", 5) == 0))
		{
			fprintf(stderr, "chip: opens %s\n", path);
		}
		if (strcmp(path, kDevice) != 0)
		{
			return s_real(path, flags, mode);
		}
		s_device = s_real("/dev/null", O_RDWR | O_CLOEXEC, 0);
		return s_device;
	}

	void* Map(void* address, size_t size, int protection, int flags, int file, off64_t offset)
	{
		static const auto s_real = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		if (file < 0 || file != s_device)
		{
			return s_real(address, size, protection, flags, file, offset);
		}
		std::lock_guard<std::mutex> hold(s_lock);
		const auto found = s_objects.find(uint32_t(offset >> kPageBits));
		if (found == s_objects.end())
		{
			errno = EINVAL;
			return MAP_FAILED;
		}
		return s_real(address, size, protection, flags, found->second.memory, 0);
	}
} // namespace

// ---- in the place of the C library's

extern "C"
{
	int open(const char* path, int flags, ...)
	{
		va_list more;
		va_start(more, flags);
		const mode_t mode = flags & O_CREAT ? mode_t(va_arg(more, int)) : 0;
		va_end(more);
		return Open(path, flags, mode);
	}

	int __open_2(const char* path, int flags)
	{
		return Open(path, flags, 0);
	}

	int access(const char* path, int mode)
	{
		static const auto s_real = Real<int (*)(const char*, int)>("access");
		return strcmp(path, kDevice) == 0 ? 0 : s_real(path, mode);
	}

	int ioctl(int file, int request, ...)
	{
		va_list more;
		va_start(more, request);
		void* const data = va_arg(more, void*);
		va_end(more);
		if (file >= 0 && file == s_device)
		{
			return Answer(_IOC_NR(unsigned(request)), data);
		}
		static const auto s_real = Real<int (*)(int, int, ...)>("ioctl");
		return s_real(file, request, data);
	}

	void* mmap(void* address, size_t size, int protection, int flags, int file, off_t offset)
	{
		return Map(address, size, protection, flags, file, offset);
	}

	void* mmap64(void* address, size_t size, int protection, int flags, int file, off64_t offset)
	{
		return Map(address, size, protection, flags, file, offset);
	}
}
