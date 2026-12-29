// A graphics chip that isn't there: /dev/kgsl-3d0, the kernel's side of an Adreno, for a driver that runs on a device
// without one. It gives memory and says of all work at once that it is done; nothing is drawn. So this shows whether a
// driver such as Turnip starts the game on a certain chip, has what the game needs and takes all its programs, and
// nothing about the picture. dev/fake_adreno.py loads it before the game (LD_PRELOAD).
//
//   FAKE_CHIP=<number>     KGSL's chip id, such as 0x43050a01 for an Adreno 740
//   FAKE_GMEM=<bytes>      its own memory, 1 MB without it
//
// The calls and their structures are those of the kernel's msm_kgsl.h.
#include <cerrno>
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
	uint32_t s_lastWork, s_lastContext;

	template <class Function>
	Function Real(const char* name)
	{
		return reinterpret_cast<Function>(dlsym(RTLD_NEXT, name));
	}

	uint64_t Number(const char* name, uint64_t otherwise)
	{
		const char* const text = getenv(name);
		return text ? strtoull(text, nullptr, 0) : otherwise;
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
			kResets = 9,
			kGmemAddress = 0x13,
			kHighestBankBit = 0x17,
			kPacking = 0x1b,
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

	int Answer(unsigned number, void* data)
	{
		std::lock_guard<std::mutex> hold(s_lock);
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
			At<uint32_t>(data, 68) = ++s_lastWork;
			return 0;
		case 0x57:
			At<uint32_t>(data, 44) = ++s_lastWork;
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
