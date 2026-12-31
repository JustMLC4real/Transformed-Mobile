// The memory of a Mali that isn't there (fake_mali.cpp).
#pragma once
#include "fake_chip.h"

namespace
{
	const uint64_t kPage = 1 << kPageBits;

	// ---- memory. Most of it has the same address for the chip as for the processor: then the driver first gets a
	// number, and the place is known once it is mapped.

	enum Flag : uint64_t
	{
		kOfProcessor = 3,
		kIsProgram = 1 << 4,
		kSameAddress = 1 << 13,
		kHasToBeMapped = 1 << 14,
		kForEvents = 1 << 19
	};

	const uint64_t kFirstNumber = 64, kLastNumber = 127; // (in pages)

	struct Memory
	{
		uint32_t object;
		uint64_t pages, flags;
	};

	std::map<uint64_t, Memory> s_memory;  // by address
	std::map<uint64_t, Memory> s_waiting; // by number

	uint64_t Keep(const Memory& it, uint64_t* flags)
	{
		if (it.flags & kSameAddress)
		{
			uint64_t number = kFirstNumber;
			for (; number <= kLastNumber && s_waiting.count(number); ++number)
			{
			}
			s_waiting[number] = it;
			*flags = it.flags | kHasToBeMapped;
			return number << kPageBits;
		}
		const uint64_t address = s_objects[it.object].address;
		s_memory[address] = it;
		*flags = it.flags;
		return address;
	}

	uint64_t Allocate(uint64_t pages, uint64_t* flags)
	{
		*flags |= *flags & kForEvents ? kSameAddress : 0;
		return Keep({MakeObject(pages << kPageBits), pages, *flags}, flags);
	}

	std::map<uint64_t, Memory>::iterator Find(uint64_t address)
	{
		auto found = s_memory.upper_bound(address);
		if (found == s_memory.begin() || (--found, address - found->first >= found->second.pages << kPageBits))
		{
			return s_memory.end();
		}
		return found;
	}

	void Free(uint64_t address)
	{
		const uint64_t number = address >> kPageBits;
		if (const auto waiting = s_waiting.find(number); waiting != s_waiting.end())
		{
			FreeObject(waiting->second.object);
			s_waiting.erase(waiting);
		}
		else if (const auto found = s_memory.find(address); found != s_memory.end())
		{
			FreeObject(found->second.object);
			s_memory.erase(found);
		}
	}

	int Query(uint64_t* data)
	{
		enum
		{
			kPhysical = 1,
			kVirtual = 2
		};

		const auto found = Find(data[0]);
		if (found == s_memory.end())
		{
			errno = EINVAL;
			return -1;
		}
		const Memory& it = found->second;
		data[0] = data[1] == kPhysical || data[1] == kVirtual ? it.pages : it.flags;
		return 0;
	}

	int Import(uint64_t* data)
	{
		const uint64_t kShared = 2;
		uint64_t* const from = reinterpret_cast<uint64_t*>(data[1]);
		if (uint32_t(data[2]) != kShared) // the processor's own memory: where it is, how large
		{
			const uint64_t pages = (from[1] + kPage - 1) >> kPageBits;
			s_memory[from[0] & ~(kPage - 1)] = {0, pages, data[0]};
			data[1] = from[0] & ~(kPage - 1);
			data[2] = pages;
			return 0;
		}
		const int file = dup(*reinterpret_cast<int*>(from));
		const uint64_t size = uint64_t(lseek(file, 0, SEEK_END)), pages = (size + kPage - 1) >> kPageBits;
		uint64_t flags = data[0];
		const uint64_t address = Keep({MakeObject(size, file), pages, flags | kSameAddress}, &flags);
		data[0] = flags;
		data[1] = address;
		data[2] = pages;
		return 0;
	}

	void* MapMemory(void* address, size_t size, int protection, int flags, uint64_t page)
	{
		static const auto s_real = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		static const auto s_unmap = Real<int (*)(void*, size_t)>("munmap");
		const uint64_t kLarge = 2 << 20, kFar = uint64_t(1) << 32;
		std::lock_guard<std::mutex> hold(s_lock);
		const auto waiting = s_waiting.find(page);
		if (waiting == s_waiting.end())
		{
			const auto found = Find(page << kPageBits);
			if (found == s_memory.end())
			{
				// A page for the kernel, to see when the process ends
				return s_real(address, size, protection, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			}
			return s_real(address, size, protection, flags, s_objects[found->second.object].memory,
				off64_t((page << kPageBits) - found->first));
		}
		const Memory it = waiting->second;
		// Programs may not lie on both sides of a multiple of 4 GB, and the chip likes large pieces at a multiple of 2
		// MB
		const uint64_t step = it.flags & kIsProgram || size >= kLarge ? kLarge : kPage;
		char* const room =
			static_cast<char*>(s_real(nullptr, size * 2 + step, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
		uint64_t place = (uint64_t(room) + step - 1) & ~(step - 1);
		if (it.flags & kIsProgram && place / kFar != (place + size - 1) / kFar)
		{
			place = (place / kFar + 1) * kFar;
		}
		s_unmap(room, size * 2 + step);
		void* const mapped = s_real(
			reinterpret_cast<void*>(place), size, protection, MAP_SHARED | MAP_FIXED, s_objects[it.object].memory, 0);
		if (mapped != MAP_FAILED)
		{
			s_memory[uint64_t(mapped)] = it;
			s_waiting.erase(waiting);
		}
		return mapped;
	}

	// Where the processor sees what the chip has at this address
	template <class Value>
	Value* AtChip(uint64_t address)
	{
		static const auto s_real = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		static std::map<uint32_t, char*> s_seen; // (what is only the chip's, for this here)
		const auto found = Find(address);
		if (found == s_memory.end() || found->second.flags & kSameAddress || !found->second.object)
		{
			return reinterpret_cast<Value*>(address);
		}
		char*& seen = s_seen[found->second.object];
		if (!seen)
		{
			const Object& object = s_objects[found->second.object];
			seen =
				static_cast<char*>(s_real(nullptr, object.size, PROT_READ | PROT_WRITE, MAP_SHARED, object.memory, 0));
		}
		return reinterpret_cast<Value*>(seen + (address - found->first));
	}

	// ---- memory that the work itself asks for, just in time

	struct Wanted // base_jit_alloc_info
	{
		uint64_t to, pages, committed, more;
		uint8_t id, bin, most, flags;
		uint8_t padding[2];
		uint16_t usage;
		uint64_t info;
	};

	std::map<uint8_t, uint64_t> s_givenToWork;

	void GiveMemory(uint64_t list, uint32_t count)
	{
		for (uint32_t i = 0; i < count; ++i)
		{
			const Wanted& it = reinterpret_cast<const Wanted*>(list)[i];
			uint64_t flags = 0;
			s_givenToWork[it.id] = Allocate(it.pages, &flags);
			*AtChip<uint64_t>(it.to) = s_givenToWork[it.id];
		}
	}

	void TakeMemory(uint64_t list, uint32_t count)
	{
		for (uint32_t i = 0; i < count; ++i)
		{
			Free(s_givenToWork[reinterpret_cast<const uint8_t*>(list)[i]]);
		}
	}
} // namespace
