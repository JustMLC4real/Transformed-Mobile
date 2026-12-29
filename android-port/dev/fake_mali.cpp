// A Mali that isn't there: /dev/mali0 with the kernel's side of Arm's chips, for Arm's own driver out of a phone's
// firmware. dev/fake_mali.py starts the game on it.
//
//   FAKE_CHIP=<number>     GPU_ID, such as 0x92020010 for a G78
//   FAKE_CORES=<mask>      which cores it has
//
// The calls and their structures are those of the kernel's mali_kbase_ioctl.h, mali_kbase_jm_ioctl.h and
// mali_base_jm_kernel.h (r54p3). The chips until the G78 are given work in jobs, of which the kernel tells when they
// are done; for the later ones see fake_mali_streams.h.
#include "fake_mali_memory.h"
#include "fake_mali_streams.h"
#include <deque>
#include <poll.h>
#include <set>
#include <string>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

namespace
{
	// ---- files: the chip's is one that can be waited for, and tells how many jobs are done that weren't read yet

	std::mutex s_filesLock;
	std::set<int> s_files;
	const char* const kDevice = "/dev/mali0";

	bool IsDevice(int file)
	{
		std::lock_guard<std::mutex> hold(s_filesLock);
		return s_files.count(file) != 0;
	}

	int OpenDevice()
	{
		const int file = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK | EFD_SEMAPHORE);
		std::lock_guard<std::mutex> hold(s_filesLock);
		s_files.insert(file);
		return file;
	}

	int SayDevice(struct stat* of)
	{
		const dev_t kNumber = makedev(10, 100);
		*of = {};
		of->st_mode = S_IFCHR | 0666;
		of->st_rdev = kNumber;
		return 0;
	}

	void TellOfFile(const char* path)
	{
		if (IsTalking() && (strncmp(path, "/dev/", 5) == 0 || strncmp(path, "/sys/", 5) == 0))
		{
			fprintf(stderr, "chip: looks at %s\n", path);
		}
	}

	// ---- what the chip says of itself

	uint32_t Chip()
	{
		static const uint32_t s_chip = uint32_t(Number("FAKE_CHIP", 0x92020010));
		return s_chip;
	}

	bool HasStreams()
	{
		const uint32_t kFirstWithStreams = 10;
		return Chip() >> 28 >= kFirstWithStreams;
	}

	// Each property is a number with the size of its value in the lowest two bits, and then that value.
	class Properties
	{
	public:
		template <class Value>
		void Add(uint32_t property, Value value)
		{
			const uint32_t kSize = sizeof value == 8 ? 3 : sizeof value == 4 ? 2 : sizeof value == 2 ? 1 : 0;
			Append(property << 2 | kSize);
			Append(value);
		}

		const std::string& Bytes() const { return m_bytes; }

	private:
		template <class Value>
		void Append(Value value)
		{
			m_bytes.append(reinterpret_cast<const char*>(&value), sizeof value);
		}

		std::string m_bytes;
	};

	std::string WhatItIs()
	{
		const uint32_t chip = Chip();
		const uint64_t cores = Number("FAKE_CORES", 0xfffff);
		const uint32_t kThreads = 1024, kRegisters = 0x10000, kL2 = 0x07130206, kTiler = 0x809;
		const uint64_t kL2Present = 1;
		Properties all;
		all.Add(1, chip >> 16);                // product
		all.Add(2, uint16_t(chip & 15));       // status
		all.Add(3, uint16_t(chip >> 4 & 255)); // minor
		all.Add(4, uint16_t(chip >> 12 & 15)); // major
		all.Add(6, uint32_t(848000));          // kHz
		all.Add(8, uint32_t(24));              // log2 of the longest program
		for (const uint32_t kind : {9, 10, 11, 80})
		{
			all.Add(kind, ~uint32_t(0)); // which kinds of picture
		}
		all.Add(12, uint64_t(6) << 30); // memory
		all.Add(82, uint8_t(1));        // engines in a core
		all.Add(13, uint8_t(6));        // L2: log2 of a line, of the whole, how many
		all.Add(14, uint8_t(19));
		all.Add(15, uint8_t(1));
		all.Add(16, uint32_t(512)); // the tiler's bins, and their levels
		all.Add(17, uint32_t(8));
		for (const uint32_t threads : {18, 19, 20, 84})
		{
			all.Add(threads, kThreads);
		}
		all.Add(21, uint16_t(kRegisters - 1));
		all.Add(22, uint8_t(4));
		all.Add(23, uint8_t(0));
		all.Add(24, uint8_t(1)); // (a real chip)
		all.Add(88, uint32_t(0));

		all.Add(25, cores);
		for (const uint32_t present : {26, 27, 28})
		{
			all.Add(present, kL2Present);
		}
		all.Add(86, uint64_t(0));
		all.Add(87, uint64_t(0));
		all.Add(29, kL2);
		all.Add(30, uint32_t(0));
		all.Add(31, uint32_t(1));      // memory for all cores alike
		all.Add(32, uint32_t(0x2830)); // addresses of 48 bits
		all.Add(33, uint32_t(0xff));
		all.Add(34, uint32_t(7)); // three slots for jobs, and what each can do
		const uint32_t kSlots[] = {0x20e, 0x1fe, 0x7e};
		for (uint32_t i = 0; i < 16; ++i)
		{
			all.Add(35 + i, i < 3 ? kSlots[i] : 0);
		}
		all.Add(51, kTiler);
		for (const uint32_t kind : {52, 53, 54, 81})
		{
			all.Add(kind, ~uint32_t(0));
		}
		all.Add(55, chip);
		for (const uint32_t threads : {56, 57, 58, 83})
		{
			all.Add(threads, kThreads);
		}
		all.Add(59, uint32_t(4) << 24 | kRegisters >> 4);
		all.Add(60, uint32_t(31)); // (the processor's cache isn't shared)
		all.Add(85, uint64_t(0));
		all.Add(61, uint32_t(1)); // one group with all cores
		all.Add(62, uint32_t(1));
		all.Add(63, uint32_t(1));
		for (uint32_t i = 0; i < 16; ++i)
		{
			all.Add(64 + i, i == 0 ? cores : uint64_t(0));
		}
		return all.Bytes();
	}

	int GiveProperties(void* data)
	{
		static const std::string s_all = WhatItIs();
		const uint32_t room = At<uint32_t>(data, 8);
		if (room)
		{
			memcpy(At<void*>(data, 0), s_all.data(), s_all.size() < room ? s_all.size() : room);
		}
		return int(s_all.size());
	}

	// ---- work: a list of jobs, of which each is done at once

	struct Job // base_jd_atom, after its number
	{
		uint64_t chain, own[2], resources;
		uint16_t resourceCount;
		uint8_t memories[2];
		uint8_t after[4];
		uint8_t number, priority, device, slot;
		uint32_t needs;
	};

	struct Done // base_jd_event_v2
	{
		uint32_t how;
		uint8_t number, padding[3];
		uint64_t own[2];
	};

	std::deque<Done> s_done;

	void DoForDriver(const Job& job)
	{
		const uint32_t kKind = 0x1f, kMakeFence = 2, kGive = 9, kTake = 10;
		const uint32_t kind = job.needs & kKind, count = job.resourceCount ? job.resourceCount : 1;
		if (kind == kMakeFence)
		{
			*reinterpret_cast<int*>(job.chain) = ReachedFence();
		}
		else if (kind == kGive)
		{
			GiveMemory(job.chain, count);
		}
		else if (kind == kTake)
		{
			TakeMemory(job.chain, count);
		}
	}

	// The draws of a chain. One of a Valhall chip has its settings in the job itself, but for those of depth and
	// stencil; an older one has nearly all of them in another place, the state of its renderer.
	void TellDraws(uint64_t chain)
	{
		const uint32_t kOldDraw = 7, kOldDrawWithVertices = 10, kDraw = 11, kFirstValhall = 9;
		const size_t kKind = 4, kNext = 6, kFlags = 32;
		const bool isValhall = Chip() >> 28 >= kFirstValhall;
		const auto placeAt = [](const uint32_t* words, size_t index)
		{
			return words[index] | uint64_t(words[index + 1]) << 32;
		};
		for (uint64_t job = chain; IsAskedForDraws() && job;)
		{
			const uint32_t* const words = AtChip<const uint32_t>(job);
			const uint32_t kind = words[kKind] >> 1 & 0x7f;
			std::vector<uint32_t> told = {words[kFlags]};
			if (isValhall && kind == kDraw)
			{
				const size_t kDepth = 42, kDepthSize = 8, kScissorEnd = 27;
				const uint32_t* const depth = AtChip<const uint32_t>(placeAt(words, kDepth));
				told.insert(told.end(), depth, depth + kDepthSize);
				TellDraw("valhall", (words[kScissorEnd] & 0xffff) + 1, told);
			}
			else if (!isValhall && (kind == kOldDraw || kind == kOldDrawWithVertices))
			{
				const size_t kState = 46, kStateSize = 16, kViewport = 56, kScissorEnd = 7;
				const uint32_t* const state = AtChip<const uint32_t>(placeAt(words, kState));
				told.insert(told.end(), state, state + kStateSize);
				TellDraw(
					"bifrost", (AtChip<const uint32_t>(placeAt(words, kViewport))[kScissorEnd] & 0xffff) + 1, told);
			}
			job = placeAt(words, kNext);
		}
	}

	void Tell(int file, const Done& done)
	{
		const uint64_t kOne = 1;
		s_done.push_back(done);
		write(file, &kOne, sizeof kOne);
	}

	int Work(const void* data, int file)
	{
		const uint32_t kForDriver = 1 << 9, kWithoutEvent = 1 << 12 | 1 << 14, kDone = 1;
		const char* jobs = At<const char*>(const_cast<void*>(data), 0);
		const uint32_t count = At<uint32_t>(const_cast<void*>(data), 8),
					   step = At<uint32_t>(const_cast<void*>(data), 12);
		const size_t kSizeWithoutNumber = 56;
		for (uint32_t i = 0; i < count; ++i, jobs += step)
		{
			const Job& job = *reinterpret_cast<const Job*>(jobs + (step > kSizeWithoutNumber ? sizeof(uint64_t) : 0));
			if (IsTalking())
			{
				fprintf(stderr, "chip: job %u needs %#x, at %#lx\n", job.number, job.needs, job.chain);
			}
			if (job.needs & kForDriver)
			{
				DoForDriver(job);
			}
			else if (job.chain)
			{
				TellDraws(job.chain);
			}
			if (!(job.needs & kWithoutEvent))
			{
				Tell(file, {kDone, job.number, {}, {job.own[0], job.own[1]}});
			}
		}
		return 0;
	}

	// Waits until there is something to tell
	// To a driver with streams: only that something happened. It looks itself what.
	void TellEvent(int file)
	{
		const uint64_t kOne = 1;
		GoOn();
		write(file, &kOne, sizeof kOne);
	}

	int AnswerOfStreams(int file, unsigned number, void* data)
	{
		enum
		{
			kRegister = 36,
			kKick = 37,
			kBind = 39,
			kRegisterMore = 40,
			kEnd = 41,
			kOldGroup = 42,
			kEndGroup = 43,
			kSignal = 44,
			kMakeQueue = 45,
			kEndQueue = 46,
			kEnqueue = 47,
			kHeap = 48,
			kEndHeap = 49,
			kWhatItHas = 51,
			kVersion = 52,
			kGroup = 58,
			kAllocateMore = 59,
			kReadPage = 60,
			kClearFaults = 61,
			kHeapSize = 62,
			kNewGroup = 63
		};

		static uint32_t s_groups, s_lastQueue;
		uint64_t* const words = static_cast<uint64_t*>(data);
		switch (number)
		{
		case kVersion:
			At<uint16_t>(data, 0) = 1;
			At<uint16_t>(data, 2) = 39;
			return 0;
		case kRegister:
		case kRegisterMore: // address, size
			s_streams[words[0]] = {words[0], At<uint32_t>(data, 8), 0, -1, nullptr, {}, {}};
			return 0;
		case kBind: // the ring, its group, its number there -> the number to map its pages with
			words[0] = BindStream(words[0], At<uint8_t>(data, 9));
			return 0;
		case kEnd:
			s_streams.erase(words[0]);
			return 0;
		case kKick:
		case kSignal:
			TellEvent(file);
			return 0;
		case kGroup:
		case kNewGroup:
		case kOldGroup:
			At<uint8_t>(data, 0) = uint8_t(s_groups);
			At<uint32_t>(data, 4) = ++s_groups;
			return 0;
		case kMakeQueue:
			At<uint8_t>(data, 0) = uint8_t(s_lastQueue++);
			return 0;
		case kEndQueue:
			s_queues.erase(At<uint8_t>(data, 0));
			return 0;
		case kEnqueue: // which, how many, the queue
			for (uint32_t i = 0; i < At<uint32_t>(data, 8); ++i)
			{
				Enqueue(At<uint8_t>(data, 12), reinterpret_cast<const Command*>(words[0])[i]);
			}
			TellEvent(file);
			return 0;
		case kHeap: // the size of a piece, how many -> the heap, its first piece
		{
			const uint32_t size = At<uint32_t>(data, 0), count = At<uint32_t>(data, 4);
			uint64_t flags = 0;
			words[0] = Allocate(1, &flags);
			words[1] = Allocate(uint64_t(size) * (count ? count : 1) >> kPageBits, &flags);
			return 0;
		}
		case kWhatItHas: // room for groups, for streams, where the groups go, the streams -> version, .., how many
		{
			const uint32_t kGroups = 8, kStreams = 8, kSuspend = 4096, kStream = 0x7085f, kChipsVersion = 0x01060000;
			const uint32_t roomForGroups = At<uint32_t>(data, 0), roomForStreams = At<uint32_t>(data, 4);
			uint32_t* const groups = At<uint32_t*>(data, 8);
			uint32_t* const streams = At<uint32_t*>(data, 16);
			for (uint32_t i = 0; i < roomForGroups && i < kGroups; ++i)
			{
				const uint32_t group[] = {0, kStreams, kSuspend, 0};
				memcpy(groups + i * 4, group, sizeof group);
			}
			for (uint32_t i = 0; i < roomForStreams && i < kGroups * kStreams; ++i)
			{
				streams[i * 2] = kStream;
				streams[i * 2 + 1] = 0;
			}
			const uint32_t all[] = {kChipsVersion, 0, kGroups, 0, kGroups * kStreams, 0};
			memcpy(data, all, sizeof all);
			return 0;
		}
		case kAllocateMore: // as the older one, and at which address
		{
			uint64_t flags = words[3];
			const uint64_t kGiven = words[4];
			uint64_t address = Allocate(words[0], &flags);
			if (kGiven && s_memory.count(address))
			{
				s_memory[kGiven] = s_memory[address];
				s_memory.erase(address);
				address = kGiven;
			}
			words[0] = flags;
			words[1] = address;
			return 0;
		}
		case kReadPage:
			words[0] = 1;
			return 0;
		case kEndGroup:
		case kEndHeap:
		case kClearFaults:
		case kHeapSize:
			return 0;
		default:
			return -1;
		}
	}

	ssize_t TellDone(int file, void* out, size_t size)
	{
		static const auto s_real = Real<ssize_t (*)(int, void*, size_t)>("read");
		pollfd until = {file, POLLIN, 0};
		poll(&until, 1, -1);
		size_t given = 0;
		std::lock_guard<std::mutex> hold(s_lock);
		if (HasStreams())
		{
			const size_t kNotification = 64;
			uint64_t one;
			s_real(file, &one, sizeof one);
			memset(out, 0, size);
			return ssize_t(size < kNotification ? size : kNotification);
		}
		for (; given + sizeof(Done) <= size && !s_done.empty(); given += sizeof(Done))
		{
			uint64_t one;
			s_real(file, &one, sizeof one);
			memcpy(static_cast<char*>(out) + given, &s_done.front(), sizeof(Done));
			s_done.pop_front();
		}
		if (!given)
		{
			errno = EAGAIN;
			return -1;
		}
		return ssize_t(given);
	}

	// ---- the calls

	int GiveText(void* data, const char* text)
	{
		const uint32_t room = At<uint32_t>(data, 8), size = uint32_t(strlen(text)) + 1;
		if (room)
		{
			memcpy(At<void*>(data, 0), text, size < room ? size : room);
		}
		return int(size);
	}

	int Answer(int file, unsigned number, void* data)
	{
		enum
		{
			kVersion = 0,
			kSetFlags = 1,
			kWork = 2,
			kProperties = 3,
			kStop = 4,
			kAllocate = 5,
			kQuery = 6,
			kFree = 7,
			kDriverVersion = 13,
			kWillGive = 14,
			kSync = 15,
			kFindPlace = 16,
			kContext = 17,
			kTimeline = 18,
			kTimelineEnd = 19,
			kCommit = 20,
			kAlias = 21,
			kImport = 22,
			kFlagsChange = 23,
			kFenceStream = 24,
			kFenceCheck = 25,
			kProfile = 27,
			kSetEvent = 28,
			kKeepMapped = 29,
			kLetGo = 30,
			kPrograms = 38,
			kTime = 50,
			kPriority = 54,
			kFewerCores = 55,
			kPowerAhead = 66
		};

		uint64_t* const words = static_cast<uint64_t*>(data);
		if (IsTalking())
		{
			fprintf(stderr, "chip: call %u", number);
			if (data && number != kStop && number != kTimelineEnd)
			{
				fprintf(stderr, " (%#lx)", words[0]);
			}
			fprintf(stderr, "\n");
		}
		std::lock_guard<std::mutex> hold(s_lock);
		if (HasStreams() && number == kVersion)
		{
			errno = EPERM; // (how the driver knows that there are streams)
			return -1;
		}
		if (HasStreams() && AnswerOfStreams(file, number, data) == 0)
		{
			return 0;
		}
		switch (number)
		{
		case kVersion: // major, minor
			At<uint16_t>(data, 0) = 11;
			At<uint16_t>(data, 2) = 46;
			return 0;
		case kWork:
			return Work(data, file);
		case kProperties:
			return GiveProperties(data);
		case kAllocate: // pages, committed, more, flags -> flags, address
		{
			uint64_t flags = words[3];
			const uint64_t address = Allocate(words[0], &flags);
			words[0] = flags;
			words[1] = address;
			return 0;
		}
		case kQuery:
			return Query(words);
		case kFree:
			Free(words[0]);
			return 0;
		case kDriverVersion:
			return GiveText(data, "K:r54p3-01eac0(GPL)");
		case kFindPlace: // address, processor's, size -> how far
		{
			const auto found = Find(words[0]);
			words[0] = found == s_memory.end() ? 0 : words[1] - found->first;
			return 0;
		}
		case kContext:
			At<uint32_t>(data, 0) = 1;
			return 0;
		case kAlias: // flags, step, how many, which -> flags, address, pages
		{
			uint64_t flags = words[0];
			const uint64_t pages = words[1] * words[2], address = Allocate(pages, &flags);
			words[0] = flags;
			words[1] = address;
			words[2] = pages;
			return 0;
		}
		case kImport:
			return Import(words);
		case kFenceStream:
			return ReachedFence();
		case kTime: // -> seconds, nanoseconds, the chip's clock, its cycles
		{
			const uint64_t now = Now(), kSecond = 1000000000, kStep = 40;
			words[0] = now / kSecond;
			words[1] = now % kSecond;
			words[2] = words[3] = now / kStep;
			return 0;
		}
		case kStop:
		{
			const uint32_t kNoMoreWork = 0x7000; // (BASE_JD_EVENT_DRV_TERMINATED)
			Tell(file, {kNoMoreWork, 0, {}, {}});
			return 0;
		}
		case kSetFlags:
		case kWillGive:
		case kSync:
		case kCommit:
		case kFlagsChange:
		case kFenceCheck:
		case kProfile:
		case kSetEvent:
		case kKeepMapped:
		case kLetGo:
		case kPrograms:
		case kPriority:
		case kFewerCores:
		case kPowerAhead:
			return 0;
		default: // (also what only a kernel for finding faults knows: kTimeline)
			if (number != kTimeline)
			{
				fprintf(stderr, "FAKE CHIP: call %u is not known\n", number);
			}
			errno = EINVAL;
			return -1;
		}
	}

	int Open(const char* path, int flags, mode_t mode)
	{
		static const auto s_real = Real<int (*)(const char*, int, ...)>("open");
		TellOfFile(path);
		return strcmp(path, kDevice) == 0 ? OpenDevice() : s_real(path, flags, mode);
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
		TellOfFile(path);
		return strcmp(path, kDevice) == 0 ? 0 : s_real(path, mode);
	}

	int stat(const char* path, struct stat* of)
	{
		static const auto s_real = Real<int (*)(const char*, struct stat*)>("stat");
		TellOfFile(path);
		return strcmp(path, kDevice) == 0 ? SayDevice(of) : s_real(path, of);
	}

	int fstat(int file, struct stat* of)
	{
		static const auto s_real = Real<int (*)(int, struct stat*)>("fstat");
		return IsDevice(file) ? SayDevice(of) : s_real(file, of);
	}

	int close(int file)
	{
		static const auto s_real = Real<int (*)(int)>("close");
		{
			std::lock_guard<std::mutex> hold(s_filesLock);
			s_files.erase(file);
		}
		return s_real(file);
	}

	ssize_t read(int file, void* out, size_t size)
	{
		static const auto s_real = Real<ssize_t (*)(int, void*, size_t)>("read");
		return IsDevice(file) ? TellDone(file, out, size) : s_real(file, out, size);
	}

	ssize_t __read_chk(int file, void* out, size_t size, size_t)
	{
		return read(file, out, size);
	}

	// What the processor can do: without the instructions for secret codes, which the emulator says it has but doesn't
	unsigned long getauxval(unsigned long kind)
	{
		static const auto s_real = Real<unsigned long (*)(unsigned long)>("getauxval");
		const unsigned long kWhatItCan = 16, kSecretCodes = 0xf << 3;
		return kind == kWhatItCan ? s_real(kind) & ~kSecretCodes : s_real(kind);
	}

	int ioctl(int file, int request, ...)
	{
		va_list more;
		va_start(more, request);
		void* const data = va_arg(more, void*);
		va_end(more);
		const unsigned kOfMali = 0x80;
		if (_IOC_TYPE(unsigned(request)) == kOfMali && IsDevice(file))
		{
			return Answer(file, _IOC_NR(unsigned(request)), data);
		}
		if (AnswerOfFile(unsigned(request), data))
		{
			return 0;
		}
		static const auto s_real = Real<int (*)(int, int, ...)>("ioctl");
		return s_real(file, request, data);
	}

	void* mmap64(void* address, size_t size, int protection, int flags, int file, off64_t offset)
	{
		static const auto s_real = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		if (file < 0 || !IsDevice(file))
		{
			return s_real(address, size, protection, flags, file, offset);
		}
		const uint64_t page = uint64_t(offset) >> kPageBits;
		const int stream = PagesOfStream(page);
		return stream >= 0 ? s_real(address, size, protection, MAP_SHARED, stream, 0)
						   : MapMemory(address, size, protection, flags, page);
	}

	void* mmap(void* address, size_t size, int protection, int flags, int file, off_t offset)
	{
		return mmap64(address, size, protection, flags, file, offset);
	}

	int munmap(void* address, size_t size)
	{
		static const auto s_real = Real<int (*)(void*, size_t)>("munmap");
		{
			std::lock_guard<std::mutex> hold(s_lock);
			const auto found = s_memory.find(uint64_t(address));
			if (found != s_memory.end() && found->second.flags & kSameAddress &&
				size >= found->second.pages << kPageBits)
			{
				FreeObject(found->second.object);
				s_memory.erase(found);
			}
		}
		return s_real(address, size);
	}
}
