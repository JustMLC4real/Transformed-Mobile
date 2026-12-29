// The work of a Mali that isn't there (fake_mali.cpp), as the chips since the G710 get it: streams of instructions,
// which can also wait for each other and write how far they are. Those instructions are followed, those that draw or
// compute aren't. What the kernel does in between, in queues of its own, is here too.
//
// The structures are those of mali_kbase_csf_ioctl.h and mali_base_csf_kernel.h (r54p3), the instructions those of
// Mesa's src/panfrost/genxml/v10.xml.
#pragma once
#include "fake_mali_memory.h"
#include <deque>
#include <vector>

namespace
{
	// ---- a stream: a ring of instructions, with for the driver a page that says until where it wrote, and one until
	// where the chip read

	struct Stream
	{
		uint64_t ring;
		uint32_t size;
		unsigned number; // in its group
		int pages;       // a file in memory
		char* seen;
		uint32_t registers[256];

		// Where it is, and where it was called from
		struct Place
		{
			uint64_t at, end;
		};

		std::vector<Place> calls;
	};

	std::map<uint64_t, Stream> s_streams; // by the ring's address
	std::vector<uint64_t> s_bound;        // the ring of each number that was given to map its pages
	const uint64_t kFirstStreamPages = 48, kStreamPages = 3;

	enum PageOfStream
	{
		kDoorbell,
		kWritten,
		kRead
	};

	uint64_t& Progress(Stream& it, PageOfStream page)
	{
		const size_t kStep = 16; // (each stream of a group has its own place in a page)
		return *reinterpret_cast<uint64_t*>(it.seen + (page << kPageBits) + it.number * kStep);
	}

	uint64_t BindStream(uint64_t ring, unsigned number)
	{
		static const auto s_map = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		Stream& it = s_streams[ring];
		it.number = number;
		it.pages = memfd_create("stream", MFD_CLOEXEC);
		ftruncate(it.pages, off_t(kStreamPages << kPageBits));
		it.seen = static_cast<char*>(
			s_map(nullptr, kStreamPages << kPageBits, PROT_READ | PROT_WRITE, MAP_SHARED, it.pages, 0));
		// The numbers are used in turn: the driver maps the pages at once
		const uint64_t kNumbers = 16;
		s_bound.push_back(ring);
		return (kFirstStreamPages + (s_bound.size() - 1) % kNumbers) << kPageBits;
	}

	// The pages of the last stream that was given this number, or -1
	int PagesOfStream(uint64_t page)
	{
		for (size_t i = s_bound.size(); i-- > 0;)
		{
			const uint64_t kNumbers = 16;
			if (kFirstStreamPages + i % kNumbers == page)
			{
				return s_streams[s_bound[i]].pages;
			}
		}
		return -1;
	}

	// ---- its instructions

	template <class Value>
	bool IsReached(uint64_t address, uint64_t value, bool isGreater)
	{
		const Value now = *AtChip<volatile Value>(address);
		return isGreater ? now > Value(value) : now <= Value(value);
	}

	bool IsTrue(unsigned condition, int32_t value)
	{
		switch (condition)
		{
		case 0:
			return value <= 0;
		case 1:
			return value > 0;
		case 2:
			return value == 0;
		case 3:
			return value != 0;
		case 4:
			return value < 0;
		case 5:
			return value >= 0;
		default:
			return true;
		}
	}

	// How often a loop goes round can be something that the chip should have computed. Nothing is computed here, so it
	// can be any number, and counting down from it would take minutes. A loop begins with the jump out of it.
	void EndLongLoop(Stream& it, uint64_t begin)
	{
		const unsigned kBranch = 22;
		const uint32_t kMost = 1000;
		uint32_t& left = it.registers[begin >> 40 & 255];
		if (begin >> 56 == kBranch && int32_t(left) > int32_t(kMost))
		{
			left = 0;
		}
	}

	// Does the instruction at the stream's place. False when it has to wait.
	bool DoNext(Stream& it)
	{
		enum
		{
			kNothing = 0,
			kSetTwo = 1,
			kSetOne = 2,
			kAddOne = 16,
			kAddTwo = 17,
			kLoad = 20,
			kStore = 21,
			kBranch = 22,
			kCall = 32,
			kJump = 33,
			kDraw = 6,
			kSyncAdd = 37,
			kSyncSet = 38,
			kSyncWait = 39,
			kStoreState = 40,
			kSyncAddTwo = 51,
			kSyncSetTwo = 52,
			kSyncWaitTwo = 53
		};

		Stream::Place& place = it.calls.back();
		const uint64_t code = *AtChip<uint64_t>(place.at);
		const unsigned kind = code >> 56, d = code >> 48 & 255, a = code >> 40 & 255, b = code >> 32 & 255;
		const auto two = [&](unsigned which) -> uint64_t&
		{
			return *reinterpret_cast<uint64_t*>(&it.registers[which & 254]);
		};
		const int64_t offset = int16_t(code);
		const uint64_t next = place.at + sizeof code;
		if (kind == kSyncWait || kind == kSyncWaitTwo)
		{
			const bool isGreater = (code >> 28 & 15) == 1;
			if (!(kind == kSyncWait ? IsReached<uint32_t>(two(a), it.registers[b], isGreater)
									: IsReached<uint64_t>(two(a), two(b), isGreater)))
			{
				return false;
			}
		}
		place.at = next;
		switch (kind)
		{
		case kDraw: // its settings are in fixed registers
			if (IsAskedForDraws())
			{
				const unsigned kScissorEnd = 43, kDepth = 52, kFlags = 57, kDepthSize = 8;
				const uint32_t* const depth = AtChip<const uint32_t>(two(kDepth));
				std::vector<uint32_t> told = {it.registers[kFlags]};
				told.insert(told.end(), depth, depth + kDepthSize);
				TellDraw("valhall", (it.registers[kScissorEnd] & 0xffff) + 1, told);
			}
			break;
		case kSetTwo:
			two(d) = code & 0xffffffffffff;
			break;
		case kSetOne:
			it.registers[d] = uint32_t(code);
			break;
		case kAddOne:
			it.registers[d] = it.registers[a] + uint32_t(code);
			break;
		case kAddTwo:
			two(d) = two(a) + uint64_t(int64_t(int32_t(code)));
			break;
		case kLoad:
		case kStore:
		{
			uint32_t* const memory = AtChip<uint32_t>(two(a) + uint64_t(offset));
			for (unsigned i = 0; i < 16; ++i)
			{
				if (code >> (16 + i) & 1)
				{
					uint32_t &one = it.registers[(d + i) & 255], &other = memory[i];
					kind == kLoad ? one = other : other = one;
				}
			}
			break;
		}
		case kBranch:
			if (IsTrue(code >> 28 & 7, int32_t(it.registers[a])))
			{
				place.at = next + uint64_t(offset) * sizeof code;
				if (offset < 0)
				{
					EndLongLoop(it, *AtChip<uint64_t>(place.at));
				}
			}
			break;
		case kCall:
			it.calls.push_back({two(a), two(a) + it.registers[b]});
			break;
		case kJump:
			place = {two(a), two(a) + it.registers[b]};
			break;
		case kSyncAdd:
			__atomic_fetch_add(AtChip<uint32_t>(two(a)), it.registers[b], __ATOMIC_SEQ_CST);
			break;
		case kSyncSet:
			__atomic_store_n(AtChip<uint32_t>(two(a)), it.registers[b], __ATOMIC_SEQ_CST);
			break;
		case kSyncAddTwo:
			__atomic_fetch_add(AtChip<uint64_t>(two(a)), two(b), __ATOMIC_SEQ_CST);
			break;
		case kSyncSetTwo:
			__atomic_store_n(AtChip<uint64_t>(two(a)), two(b), __ATOMIC_SEQ_CST);
			break;
		case kStoreState: // (the chip's clock, or something that is counted)
			*AtChip<uint64_t>(two(a) + uint64_t(offset)) = b <= 1 ? Now() / 40 : 0;
			break;
		}
		return true;
	}

	// Drivers of before r54 (seen: r32) have each stream at the beginning of its own pages.
	void FindPlaceInPage(Stream& it)
	{
		const unsigned number = it.number;
		if (number && !Progress(it, kWritten))
		{
			it.number = 0;
			it.number = Progress(it, kWritten) ? 0 : number;
		}
	}

	// Goes on until the end or until it has to wait. True if it got any further.
	bool Follow(Stream& it)
	{
		if (!it.seen)
		{
			return false;
		}
		FindPlaceInPage(it);
		bool isFurther = false;
		uint64_t& read = Progress(it, kRead);
		while (!it.calls.empty() || read != __atomic_load_n(&Progress(it, kWritten), __ATOMIC_SEQ_CST))
		{
			if (it.calls.empty())
			{
				const uint64_t at = it.ring + read % it.size;
				it.calls.push_back({at, at + sizeof(uint64_t)});
				read += sizeof(uint64_t);
			}
			if (it.calls.back().at >= it.calls.back().end)
			{
				it.calls.pop_back();
				continue;
			}
			if (!DoNext(it))
			{
				break;
			}
			isFurther = true;
		}
		return isFurther;
	}

	// ---- the kernel's own queues

	struct Command // base_kcpu_command
	{
		uint8_t kind, padding[7];
		uint64_t list;
		uint32_t count, more;
	};

	struct Condition // base_cqs_wait_info and the others with an address and a value
	{
		uint64_t address, value;
		uint8_t operation, isTwo, padding[6];
	};

	struct Step
	{
		uint8_t kind;
		std::vector<Condition> conditions;
	};

	std::map<uint8_t, std::deque<Step>> s_queues;

	enum KindOfCommand
	{
		kSignalFence = 0,
		kWaitFence = 1,
		kWait = 2,
		kSet = 3,
		kWaitUntil = 4,
		kSetTo = 5,
		kGiveMemory = 9,
		kTakeMemory = 10
	};

	void Enqueue(uint8_t queue, const Command& command)
	{
		Step step = {command.kind, {}};
		const auto* const words = reinterpret_cast<const uint64_t*>(command.list);
		for (uint32_t i = 0; i < command.count; ++i)
		{
			switch (command.kind)
			{
			case kWait:
				step.conditions.push_back({words[i * 2], uint32_t(words[i * 2 + 1]), 1, 0, {}});
				break;
			case kSet:
				step.conditions.push_back({words[i], 1, 0, 0, {}});
				break;
			case kWaitUntil:
			case kSetTo:
				step.conditions.push_back(reinterpret_cast<const Condition*>(words)[i]);
				break;
			}
		}
		// What only gives something doesn't have to wait: all work is done at once
		if (command.kind == kSignalFence)
		{
			*reinterpret_cast<int*>(command.list) = ReachedFence();
		}
		else if (command.kind == kGiveMemory)
		{
			GiveMemory(command.list, uint8_t(command.count));
		}
		else if (command.kind == kTakeMemory)
		{
			TakeMemory(command.list, uint8_t(command.count));
		}
		else if (!step.conditions.empty())
		{
			s_queues[queue].push_back(step);
		}
	}

	bool DoStep(const Step& step)
	{
		if (step.kind == kWait || step.kind == kWaitUntil)
		{
			for (const Condition& it : step.conditions)
			{
				if (!(it.isTwo ? IsReached<uint64_t>(it.address, it.value, it.operation)
							   : IsReached<uint32_t>(it.address, it.value, it.operation)))
				{
					return false;
				}
			}
			return true;
		}
		for (const Condition& it : step.conditions)
		{
			if (it.isTwo)
			{
				uint64_t& value = *AtChip<uint64_t>(it.address);
				value = it.operation ? it.value : value + it.value;
			}
			else
			{
				uint32_t& value = *AtChip<uint32_t>(it.address);
				value = it.operation ? uint32_t(it.value) : value + uint32_t(it.value);
			}
		}
		return true;
	}

	// All streams and queues go on, for as long as one of them gets further.
	void GoOn()
	{
		for (bool isFurther = true; isFurther;)
		{
			isFurther = false;
			for (auto& [ring, stream] : s_streams)
			{
				isFurther |= Follow(stream);
			}
			for (auto& [number, steps] : s_queues)
			{
				for (; !steps.empty() && DoStep(steps.front()); steps.pop_front())
				{
					isFurther = true;
				}
			}
		}
	}
} // namespace
