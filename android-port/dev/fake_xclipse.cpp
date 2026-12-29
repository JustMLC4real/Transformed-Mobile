// An Xclipse of Samsung's that isn't there: /dev/dri/renderD128 with the kernel's side of an AMD chip, for RADV Xclipse
// (github.com/JimVulkan/radv-xclipse). dev/fake_xclipse.py starts the game on it. What the chip says of itself is in
// Mesa's amdgpu_devices.c, which has an Xclipse 920.
//
//   FAKE_FILES=<folder>    has the files of the kernel that the driver looks at, in dev/dri and sys/dev/char
//   FAKE_CHIP=<number>     chip_rev, such as 0x04600200 for an Xclipse 960; without it a 920
//
// The calls and their structures are those of the kernel's drm.h and amdgpu_drm.h.
#include "fake_chip.h"
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <sys/sysmacros.h>

extern "C"
{
#include "amdgpu_devices.h"
#include "drm-uapi/drm.h"
}

namespace
{
	// The chip has two files: to draw, and for the screen
	const char* const kDevices[] = {"/dev/dri/renderD128", "/dev/dri/card0"};
	const dev_t kNumbers[] = {makedev(226, 128), makedev(226, 0)};

	// ---- files

	std::string PlaceOf(const char* path)
	{
		const char* const folder = getenv("FAKE_FILES");
		bool isOfChip = false;
		for (const char* const start :
			{"/dev/dri", "/sys/dev/char/226:", "/sys/bus/platform/drivers/sgpu", "/sys/class/drm"})
		{
			isOfChip |= strncmp(path, start, strlen(start)) == 0;
		}
		if (IsTalking() && (isOfChip || strncmp(path, "/sys/", 5) == 0))
		{
			fprintf(stderr, "chip: looks at %s\n", path);
		}
		return isOfChip && folder ? std::string(folder) + path : path;
	}

	// Which of the chip's files it is, or -1
	int WhichDevice(ino_t file)
	{
		static const auto s_real = Real<int (*)(const char*, struct stat*)>("stat");
		static ino_t s_files[2];
		for (int i = 0; i < 2; ++i)
		{
			struct stat of = {};
			if (!s_files[i] && s_real(PlaceOf(kDevices[i]).c_str(), &of) == 0)
			{
				s_files[i] = of.st_ino;
			}
			if (file == s_files[i])
			{
				return i;
			}
		}
		return -1;
	}

	// The files that stand for the chip say that they are one.
	int Correct(int result, struct stat* of)
	{
		const int which = result == 0 ? WhichDevice(of->st_ino) : -1;
		if (which >= 0)
		{
			of->st_mode = S_IFCHR | 0666;
			of->st_rdev = kNumbers[which];
		}
		return result;
	}

	bool IsDevice(int file)
	{
		static const auto s_real = Real<int (*)(int, struct stat*)>("fstat");
		struct stat of = {};
		return file >= 0 && s_real(file, &of) == 0 && WhichDevice(of.st_ino) >= 0;
	}

	// ---- what the chip says of itself

	const amdgpu_device& Chip()
	{
		static const amdgpu_device s_chip = []
		{
			amdgpu_device chip = {};
			for (size_t i = 0; i < num_amdgpu_devices; ++i)
			{
				if (strcmp(amdgpu_devices[i].name, "xclipse920") == 0)
				{
					chip = amdgpu_devices[i];
				}
			}
			const uint32_t revision = uint32_t(Number("FAKE_CHIP", chip.dev.chip_rev));
			const uint32_t kNewerFamily = 147;
			if (revision != chip.dev.chip_rev)
			{
				chip.dev.chip_rev = revision;
				chip.dev.family = kNewerFamily;
			}
			for (drm_amdgpu_heap_info* const heap : {&chip.mem.vram, &chip.mem.cpu_accessible_vram, &chip.mem.gtt})
			{
				heap->usable_heap_size = heap->total_heap_size;
				heap->heap_usage = 0;
				heap->max_allocation = heap->total_heap_size * 3 / 4;
			}
			return chip;
		}();
		return s_chip;
	}

	template <class Value>
	int Give(const drm_amdgpu_info& asked, const Value& value)
	{
		memcpy(reinterpret_cast<void*>(asked.return_pointer), &value,
			asked.return_size < sizeof value ? asked.return_size : sizeof value);
		return 0;
	}

	int GiveRegisters(const drm_amdgpu_info& asked)
	{
		uint32_t* const values = reinterpret_cast<uint32_t*>(asked.return_pointer);
		for (uint32_t i = 0; i < asked.read_mmr_reg.count; ++i)
		{
			const uint32_t* known = Chip().mmr_regs;
			for (uint32_t j = 0; j < Chip().mmr_reg_count; ++j, known += 3)
			{
				if (known[0] == asked.read_mmr_reg.dword_offset + i && known[1] == asked.read_mmr_reg.instance)
				{
					values[i] = known[2];
				}
			}
		}
		return 0;
	}

	int GetInfo(const drm_amdgpu_info& asked)
	{
		memset(reinterpret_cast<void*>(asked.return_pointer), 0, asked.return_size);
		const amdgpu_device& chip = Chip();
		switch (asked.query)
		{
		case AMDGPU_INFO_ACCEL_WORKING:
			return Give(asked, 1);
		case AMDGPU_INFO_HW_IP_INFO:
			return asked.query_hw_ip.type == AMDGPU_HW_IP_GFX       ? Give(asked, chip.hw_ip_gfx)
				   : asked.query_hw_ip.type == AMDGPU_HW_IP_COMPUTE ? Give(asked, chip.hw_ip_compute)
																	: 0;
		case AMDGPU_INFO_HW_IP_COUNT:
			return Give(asked, int(asked.query_hw_ip.type <= AMDGPU_HW_IP_COMPUTE));
		case AMDGPU_INFO_FW_VERSION:
			return asked.query_fw.fw_type == AMDGPU_INFO_FW_GFX_ME    ? Give(asked, chip.fw_gfx_me)
				   : asked.query_fw.fw_type == AMDGPU_INFO_FW_GFX_PFP ? Give(asked, chip.fw_gfx_pfp)
				   : asked.query_fw.fw_type == AMDGPU_INFO_FW_GFX_MEC ? Give(asked, chip.fw_gfx_mec)
																	  : 0;
		case AMDGPU_INFO_READ_MMR_REG:
			return GiveRegisters(asked);
		case AMDGPU_INFO_DEV_INFO:
			return Give(asked, chip.dev);
		case AMDGPU_INFO_MEMORY:
			return Give(asked, chip.mem);
		case AMDGPU_INFO_TIMESTAMP:
			return Give(asked, Now() / 10);
		case AMDGPU_INFO_MAX_IBS: // (Samsung's kernel is older than this question)
			errno = EINVAL;
			return -1;
		default: // (how much is in use, what went wrong: nothing)
			return 0;
		}
	}

	// ---- what work and the processor wait for: reached or not, and with a number how far

	struct Mark
	{
		bool isReached;
		uint64_t point;
	};

	std::map<uint32_t, Mark> s_marks;
	uint32_t s_lastNumber;

	void Reach(uint32_t mark, uint64_t point)
	{
		Mark& it = s_marks[mark];
		it.isReached = true;
		it.point = it.point > point ? it.point : point;
	}

	uint32_t MakeMark(bool isReached)
	{
		s_marks[++s_lastNumber] = {isReached, 0};
		return s_lastNumber;
	}

	int WaitForMarks(
		const uint32_t* marks, const uint64_t* points, uint32_t count, bool isAll, uint64_t end, uint32_t* first)
	{
		const useconds_t kStep = 100;
		for (;;)
		{
			{
				std::lock_guard<std::mutex> hold(s_lock);
				uint32_t reached = 0;
				for (uint32_t i = 0; i < count; ++i)
				{
					const Mark& mark = s_marks[marks[i]];
					if (points && points[i] ? mark.point >= points[i] : mark.isReached)
					{
						*first = reached++ == 0 ? i : *first;
					}
				}
				if (reached == count || (!isAll && reached > 0))
				{
					return 0;
				}
			}
			if (Now() >= end)
			{
				errno = ETIME;
				return -1;
			}
			usleep(kStep);
		}
	}

	template <class Item>
	const Item* List(uint64_t place)
	{
		return reinterpret_cast<const Item*>(place);
	}

	int AnswerOfMarks(unsigned number, void* data)
	{
		if (number == _IOC_NR(DRM_IOCTL_SYNCOBJ_WAIT))
		{
			auto& it = *static_cast<drm_syncobj_wait*>(data);
			return WaitForMarks(List<uint32_t>(it.handles), nullptr, it.count_handles,
				it.flags & DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL, uint64_t(it.timeout_nsec), &it.first_signaled);
		}
		if (number == _IOC_NR(DRM_IOCTL_SYNCOBJ_TIMELINE_WAIT))
		{
			auto& it = *static_cast<drm_syncobj_timeline_wait*>(data);
			return WaitForMarks(List<uint32_t>(it.handles), List<uint64_t>(it.points), it.count_handles,
				it.flags & DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL, uint64_t(it.timeout_nsec), &it.first_signaled);
		}
		std::lock_guard<std::mutex> hold(s_lock);
		switch (number)
		{
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_CREATE):
		{
			auto& it = *static_cast<drm_syncobj_create*>(data);
			it.handle = MakeMark(it.flags & DRM_SYNCOBJ_CREATE_SIGNALED);
			return 0;
		}
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_DESTROY):
			s_marks.erase(static_cast<drm_syncobj_destroy*>(data)->handle);
			return 0;
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_HANDLE_TO_FD):
			static_cast<drm_syncobj_handle*>(data)->fd = ReachedFence();
			return 0;
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_FD_TO_HANDLE):
		{
			auto& it = *static_cast<drm_syncobj_handle*>(data);
			it.flags& DRM_SYNCOBJ_FD_TO_HANDLE_FLAGS_IMPORT_SYNC_FILE ? Reach(it.handle, 0)
																	  : void(it.handle = MakeMark(true));
			return 0;
		}
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_RESET):
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_SIGNAL):
		{
			const auto& it = *static_cast<drm_syncobj_array*>(data);
			for (uint32_t i = 0; i < it.count_handles; ++i)
			{
				s_marks[List<uint32_t>(it.handles)[i]] = {number == _IOC_NR(DRM_IOCTL_SYNCOBJ_SIGNAL), 0};
			}
			return 0;
		}
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_TIMELINE_SIGNAL):
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_QUERY):
		{
			const auto& it = *static_cast<drm_syncobj_timeline_array*>(data);
			uint64_t* const points = reinterpret_cast<uint64_t*>(it.points);
			for (uint32_t i = 0; i < it.count_handles; ++i)
			{
				const uint32_t mark = List<uint32_t>(it.handles)[i];
				if (number == _IOC_NR(DRM_IOCTL_SYNCOBJ_QUERY))
				{
					points[i] = s_marks[mark].point;
				}
				else
				{
					Reach(mark, points[i]);
				}
			}
			return 0;
		}
		case _IOC_NR(DRM_IOCTL_SYNCOBJ_TRANSFER):
		{
			const auto& it = *static_cast<drm_syncobj_transfer*>(data);
			Reach(it.dst_handle, it.dst_point);
			return 0;
		}
		default:
			fprintf(stderr, "FAKE CHIP: call %#x is not known\n", number);
			errno = EINVAL;
			return -1;
		}
	}

	// ---- the work itself: nothing is drawn, but what it writes to say how far it is, is written. The driver looks
	// there.

	struct Mapping
	{
		uint64_t size, offset;
		uint32_t object;
	};

	std::map<uint64_t, Mapping> s_mappings; // by where the chip sees them
	std::map<uint32_t, char*> s_seen;       // where the processor sees an object, for this here

	template <class Value>
	Value* AtChip(uint64_t address)
	{
		static const auto s_map = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		address &= 0xffffffffffff;
		auto found = s_mappings.upper_bound(address);
		if (found == s_mappings.begin() || (--found, address - found->first >= found->second.size))
		{
			return nullptr;
		}
		const Mapping& mapping = found->second;
		const Object& object = s_objects[mapping.object];
		char*& seen = s_seen[mapping.object];
		if (!seen)
		{
			seen =
				static_cast<char*>(s_map(nullptr, object.size, PROT_READ | PROT_WRITE, MAP_SHARED, object.memory, 0));
		}
		return reinterpret_cast<Value*>(seen + mapping.offset + (address - found->first));
	}

	uint64_t Two(const uint32_t* words)
	{
		return words[0] | uint64_t(words[1]) << 32;
	}

	// The registers with the settings of a draw, by their number in words from the first of that kind (0x28000)
	std::map<uint32_t, uint32_t> s_registers;

	void TellDraw()
	{
		if (!IsAskedForDraws())
		{
			return;
		}
		// The Xclipse 960 has some in another place. Those were found by what the driver put there for known settings.
		const uint32_t kFirstNewer = 4;
		const bool isNewer = Chip().dev.chip_rev >> 24 >= kFirstNewer;
		const uint32_t kScissorEnd = 0x254 / 4, kDepth = 0x800 / 4, kWhen = 0x80c / 4, kSlope = 0xb80 / 4;
		const uint32_t kStencilOperations = (isNewer ? 0x804 : 0x42c) / 4,
					   kStencilNumbers = (isNewer ? 0x3e8 : 0x430) / 4, kSides = (isNewer ? 0x810 : 0x814) / 4;
		TellRegisters(s_registers[kScissorEnd] & 0x7fff, s_registers);
		::TellDraw("xclipse", s_registers[kScissorEnd] & 0x7fff,
			{s_registers[kDepth], s_registers[kStencilOperations], s_registers[kStencilNumbers], s_registers[kSides],
				s_registers[kSlope], s_registers[kWhen]});
	}

	void Follow(uint64_t address, uint32_t count, int depth = 0)
	{
		enum
		{
			kDrawOfList = 0x27,
			kDrawWithout = 0x2d,
			kDrawOfPart = 0x35,
			kSetRegisters = 0x69,
			kSetPairs = 0xb8,
			kSetPackedPairs = 0xb9,
			kWriteData = 0x37,
			kMoreWork = 0x3f,
			kEvent = 0x46,
			kWhenDone = 0x49
		};

		const int kDeepest = 4;
		const uint32_t* words = AtChip<const uint32_t>(address);
		if (!words || depth > kDeepest)
		{
			return;
		}
		for (const uint32_t* const end = words + count; words < end;)
		{
			const uint32_t head = *words++;
			const uint32_t kFill = 0xffff1000;
			if (head >> 30 != 3 || head == kFill)
			{
				continue; // (one word to fill up)
			}
			const uint32_t size = (head >> 16 & 0x3fff) + 1;
			switch (head >> 8 & 0xff)
			{
			case kDrawOfList:
			case kDrawWithout:
			case kDrawOfPart:
				TellDraw();
				break;
			case kSetRegisters: // the first, and what goes in it and the next ones
				for (uint32_t i = 1; i < size; ++i)
				{
					s_registers[(words[0] & 0xffff) + i - 1] = words[i];
				}
				break;
			case kSetPairs: // which one, and what goes in it
				for (uint32_t i = 0; i + 1 < size; i += 2)
				{
					s_registers[words[i] & 0xffff] = words[i + 1];
				}
				break;
			case kSetPackedPairs: // how many, and then two numbers in a word and what goes in each
				for (uint32_t i = 1; i + 2 < size; i += 3)
				{
					s_registers[words[i] & 0xffff] = words[i + 1];
					s_registers[words[i] >> 16] = words[i + 2];
				}
				break;
			case kWriteData: // how, where, what
				if (uint32_t* const to = AtChip<uint32_t>(Two(words + 1)); to && (words[0] >> 8 & 15) == 5)
				{
					memcpy(to, words + 3, (size - 3) * sizeof *to);
				}
				break;
			case kEvent: // which, where: how many pixels passed until now, by each of the chip's parts that count them
			{
				const uint32_t kPixelsPassed = 21, kMostParts = 16, kPart = 2;
				uint64_t* const to =
					(words[0] & 0x3f) == kPixelsPassed && size >= 3 ? AtChip<uint64_t>(Two(words + 1)) : nullptr;
				for (uint32_t i = 0; to && i < Chip().dev.num_rb_pipes && i < kMostParts; ++i)
				{
					to[i * kPart] = uint64_t(1) << 63; // (none, and that is certain)
				}
				break;
			}
			case kWhenDone: // what is done, what to write, where, the value
			{
				const uint32_t kind = words[1] >> 29;
				if (uint64_t* const to = kind ? AtChip<uint64_t>(Two(words + 2)) : nullptr)
				{
					const uint64_t value = kind <= 2 ? Two(words + 4) : Now() / 10;
					memcpy(to, &value, kind == 1 ? sizeof(uint32_t) : sizeof value);
				}
				break;
			}
			case kMoreWork: // where, how many words
				Follow(Two(words), words[2] & 0xfffff, depth + 1);
				if (words[2] >> 20 & 1) // (instead of the rest)
				{
					return;
				}
				break;
			}
			words += size;
		}
	}

	void MapForChip(const drm_amdgpu_gem_va& it)
	{
		const uint64_t address = it.va_address & 0xffffffffffff;
		if (it.operation == AMDGPU_VA_OP_UNMAP || it.operation == AMDGPU_VA_OP_CLEAR)
		{
			s_mappings.erase(address);
		}
		else if (it.handle)
		{
			s_mappings[address] = {it.map_size, it.offset_in_bo, it.handle};
		}
	}

	// ---- the other calls

	// What the work has to reach is reached.
	void Work(const drm_amdgpu_cs_in& work)
	{
		for (uint32_t i = 0; i < work.num_chunks; ++i)
		{
			const auto& part = *List<drm_amdgpu_cs_chunk>(List<uint64_t>(work.chunks)[i]);
			const size_t bytes = part.length_dw * sizeof(uint32_t);
			if (part.chunk_id == AMDGPU_CHUNK_ID_IB)
			{
				const auto& commands = *List<drm_amdgpu_cs_chunk_ib>(part.chunk_data);
				Follow(commands.va_start, commands.ib_bytes / sizeof(uint32_t));
			}
			else if (part.chunk_id == AMDGPU_CHUNK_ID_SYNCOBJ_OUT)
			{
				const auto* const marks = List<drm_amdgpu_cs_chunk_sem>(part.chunk_data);
				for (size_t j = 0; j < bytes / sizeof *marks; ++j)
				{
					Reach(marks[j].handle, 0);
				}
			}
			else if (part.chunk_id == AMDGPU_CHUNK_ID_SYNCOBJ_TIMELINE_SIGNAL)
			{
				const auto* const marks = List<drm_amdgpu_cs_chunk_syncobj>(part.chunk_data);
				for (size_t j = 0; j < bytes / sizeof *marks; ++j)
				{
					Reach(marks[j].handle, marks[j].point);
				}
			}
		}
	}

	int GiveVersion(drm_version& it)
	{
		it.version_major = 3;
		it.version_minor = 40;
		it.version_patchlevel = 0;
		const auto give = [](const char* text, char* to, __kernel_size_t& size)
		{
			if (to && size >= strlen(text))
			{
				memcpy(to, text, strlen(text));
			}
			size = strlen(text);
		};
		give("amdgpu", it.name, it.name_len);
		give("20150101", it.date, it.date_len);
		give("AMD GPU", it.desc, it.desc_len);
		return 0;
	}

	int Answer(unsigned number, void* data)
	{
		if (IsTalking())
		{
			const uint32_t* const words = static_cast<const uint32_t*>(data);
			fprintf(stderr, "chip: call %#x (%#x %#x %#x %#x)\n", number, words[0], words[1], words[2], words[3]);
		}
		const unsigned kFirstOfMarks = _IOC_NR(DRM_IOCTL_SYNCOBJ_CREATE), kLastOfMarks = 0xcf;
		if (number >= kFirstOfMarks && number <= kLastOfMarks)
		{
			return AnswerOfMarks(number, data);
		}
		const unsigned kOfSamsung = 0x5d; // (DRM_SGPU_INSTANCE_DATA of its libdrm_sgpu)
		// (since the Xclipse 960; its driver goes on without an answer)
		const unsigned kAlsoOfSamsung = 0x5b, kMoreOfSamsung = 0x5f;
		std::lock_guard<std::mutex> hold(s_lock);
		switch (number)
		{
		case _IOC_NR(DRM_IOCTL_VERSION):
			return GiveVersion(*static_cast<drm_version*>(data));
		case _IOC_NR(DRM_IOCTL_GET_CAP):
		{
			auto& it = *static_cast<drm_get_cap*>(data);
			it.value = it.capability == DRM_CAP_PRIME
						   ? DRM_PRIME_CAP_IMPORT | DRM_PRIME_CAP_EXPORT
						   : it.capability == DRM_CAP_SYNCOBJ || it.capability == DRM_CAP_SYNCOBJ_TIMELINE;
			return 0;
		}
		case _IOC_NR(DRM_IOCTL_GEM_CLOSE):
		{
			const uint32_t object = static_cast<drm_gem_close*>(data)->handle;
			if (const auto seen = s_seen.find(object); seen != s_seen.end())
			{
				munmap(seen->second, s_objects[object].size);
				s_seen.erase(seen);
			}
			FreeObject(object);
			return 0;
		}
		case _IOC_NR(DRM_IOCTL_PRIME_HANDLE_TO_FD):
		{
			auto& it = *static_cast<drm_prime_handle*>(data);
			it.fd = dup(s_objects[it.handle].memory);
			return 0;
		}
		case _IOC_NR(DRM_IOCTL_PRIME_FD_TO_HANDLE):
		{
			auto& it = *static_cast<drm_prime_handle*>(data);
			const off_t size = lseek(it.fd, 0, SEEK_END);
			it.handle = MakeObject(size > 0 ? uint64_t(size) : 1, dup(it.fd));
			return 0;
		}
		case DRM_COMMAND_BASE + DRM_AMDGPU_GEM_CREATE:
		{
			auto& it = *static_cast<drm_amdgpu_gem_create*>(data);
			const uint32_t id = MakeObject(it.in.bo_size);
			it.out = {id, 0};
			return 0;
		}
		case DRM_COMMAND_BASE + DRM_AMDGPU_GEM_MMAP:
		{
			auto& it = *static_cast<drm_amdgpu_gem_mmap*>(data);
			it.out.addr_ptr = uint64_t(it.in.handle) << kPageBits;
			return 0;
		}
		case DRM_COMMAND_BASE + DRM_AMDGPU_GEM_USERPTR:
			static_cast<drm_amdgpu_gem_userptr*>(data)->handle =
				MakeObject(static_cast<drm_amdgpu_gem_userptr*>(data)->size);
			return 0;
		case DRM_COMMAND_BASE + DRM_AMDGPU_GEM_OP:
		{
			const auto& it = *static_cast<drm_amdgpu_gem_op*>(data);
			if (it.op == AMDGPU_GEM_OP_GET_GEM_CREATE_INFO)
			{
				*reinterpret_cast<drm_amdgpu_gem_create_in*>(it.value) = {
					s_objects[it.handle].size, 1 << kPageBits, AMDGPU_GEM_DOMAIN_GTT, 0};
			}
			return 0;
		}
		case DRM_COMMAND_BASE + DRM_AMDGPU_CTX:
		{
			auto& it = *static_cast<drm_amdgpu_ctx*>(data);
			const bool isNew = it.in.op == AMDGPU_CTX_OP_ALLOC_CTX;
			memset(&it, 0, sizeof it);
			it.out.alloc.ctx_id = isNew ? ++s_lastNumber : 0;
			return 0;
		}
		case DRM_COMMAND_BASE + DRM_AMDGPU_BO_LIST:
			static_cast<drm_amdgpu_bo_list*>(data)->out = {++s_lastNumber, 0};
			return 0;
		case DRM_COMMAND_BASE + DRM_AMDGPU_CS:
		{
			auto& it = *static_cast<drm_amdgpu_cs*>(data);
			Work(it.in);
			it.out.handle = ++s_lastNumber;
			return 0;
		}
		case DRM_COMMAND_BASE + DRM_AMDGPU_WAIT_CS:
			static_cast<drm_amdgpu_wait_cs*>(data)->out.status = 0; // (done)
			return 0;
		case DRM_COMMAND_BASE + DRM_AMDGPU_GEM_WAIT_IDLE:
			static_cast<drm_amdgpu_gem_wait_idle*>(data)->out = {0, 0};
			return 0;
		case DRM_COMMAND_BASE + DRM_AMDGPU_WAIT_FENCES:
			static_cast<drm_amdgpu_wait_fences*>(data)->out = {1, 0}; // (reached)
			return 0;
		case DRM_COMMAND_BASE + DRM_AMDGPU_INFO:
			return GetInfo(*static_cast<const drm_amdgpu_info*>(data));
		case DRM_COMMAND_BASE + kOfSamsung: // something to count by: made or no longer needed
			At<uint32_t>(data, 0) = ++s_lastNumber;
			return 0;
		case DRM_COMMAND_BASE + kAlsoOfSamsung:
		case DRM_COMMAND_BASE + kMoreOfSamsung:
			errno = EINVAL;
			return -1;
		case DRM_COMMAND_BASE + DRM_AMDGPU_GEM_VA:
			MapForChip(*static_cast<const drm_amdgpu_gem_va*>(data));
			return 0;
		case DRM_COMMAND_BASE + DRM_AMDGPU_GEM_METADATA:
		case DRM_COMMAND_BASE + DRM_AMDGPU_VM:
		case DRM_COMMAND_BASE + DRM_AMDGPU_SCHED:
			return 0;
		default:
			fprintf(stderr, "FAKE CHIP: call %#x is not known\n", number);
			errno = EINVAL;
			return -1;
		}
	}

	void* Map(void* address, size_t size, int protection, int flags, int file, off64_t offset)
	{
		static const auto s_real = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		if (!IsDevice(file))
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
		static const auto s_real = Real<int (*)(const char*, int, ...)>("open");
		va_list more;
		va_start(more, flags);
		const mode_t mode = flags & O_CREAT ? mode_t(va_arg(more, int)) : 0;
		va_end(more);
		return s_real(PlaceOf(path).c_str(), flags, mode);
	}

	int __open_2(const char* path, int flags)
	{
		return open(path, flags);
	}

	int openat(int folder, const char* path, int flags, ...)
	{
		static const auto s_real = Real<int (*)(int, const char*, int, ...)>("openat");
		va_list more;
		va_start(more, flags);
		const mode_t mode = flags & O_CREAT ? mode_t(va_arg(more, int)) : 0;
		va_end(more);
		return s_real(folder, PlaceOf(path).c_str(), flags, mode);
	}

	FILE* fopen(const char* path, const char* how)
	{
		static const auto s_real = Real<FILE* (*)(const char*, const char*)>("fopen");
		return s_real(PlaceOf(path).c_str(), how);
	}

	DIR* opendir(const char* path)
	{
		static const auto s_real = Real<DIR* (*)(const char*)>("opendir");
		return s_real(PlaceOf(path).c_str());
	}

	int scandir(
		const char* path, dirent*** out, int (*isWanted)(const dirent*), int (*compare)(const dirent**, const dirent**))
	{
		static const auto s_real =
			Real<int (*)(const char*, dirent***, int (*)(const dirent*), int (*)(const dirent**, const dirent**))>(
				"scandir");
		return s_real(PlaceOf(path).c_str(), out, isWanted, compare);
	}

	// What the processor can do: without the instructions for secret codes, which the emulator says it has but doesn't
	unsigned long getauxval(unsigned long kind)
	{
		static const auto s_real = Real<unsigned long (*)(unsigned long)>("getauxval");
		const unsigned long kWhatItCan = 16, kSecretCodes = 0xf << 3;
		return kind == kWhatItCan ? s_real(kind) & ~kSecretCodes : s_real(kind);
	}

	int access(const char* path, int mode)
	{
		static const auto s_real = Real<int (*)(const char*, int)>("access");
		return s_real(PlaceOf(path).c_str(), mode);
	}

	ssize_t readlink(const char* path, char* out, size_t size)
	{
		static const auto s_real = Real<ssize_t (*)(const char*, char*, size_t)>("readlink");
		return s_real(PlaceOf(path).c_str(), out, size);
	}

	int stat(const char* path, struct stat* of)
	{
		static const auto s_real = Real<int (*)(const char*, struct stat*)>("stat");
		return Correct(s_real(PlaceOf(path).c_str(), of), of);
	}

	int lstat(const char* path, struct stat* of)
	{
		static const auto s_real = Real<int (*)(const char*, struct stat*)>("lstat");
		return Correct(s_real(PlaceOf(path).c_str(), of), of);
	}

	int fstat(int file, struct stat* of)
	{
		static const auto s_real = Real<int (*)(int, struct stat*)>("fstat");
		return Correct(s_real(file, of), of);
	}

	int fstatat(int folder, const char* path, struct stat* of, int flags)
	{
		static const auto s_real = Real<int (*)(int, const char*, struct stat*, int)>("fstatat");
		return Correct(s_real(folder, PlaceOf(path).c_str(), of, flags), of);
	}

	int ioctl(int file, int request, ...)
	{
		va_list more;
		va_start(more, request);
		void* const data = va_arg(more, void*);
		va_end(more);
		if (_IOC_TYPE(unsigned(request)) == DRM_IOCTL_BASE && IsDevice(file))
		{
			return Answer(_IOC_NR(unsigned(request)), data);
		}
		if (AnswerOfFile(unsigned(request), data))
		{
			return 0;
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
