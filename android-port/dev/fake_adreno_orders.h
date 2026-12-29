// The orders for an Adreno that isn't there (fake_adreno.cpp): a stream of words that puts numbers in registers and
// says when to draw. They are followed only to know what the registers hold at each draw, for dev/driver_states.py.
//
// The words are those of Mesa's src/freedreno/registers/adreno/adreno_pm4.xml.
#pragma once
#include "fake_chip.h"

namespace
{
	std::map<uint32_t, uint32_t> s_registers;

	// Where the processor sees what the chip has at this address, with how much there is of it. Null if there is
	// nothing.
	const uint32_t* WordsAt(uint64_t address, uint64_t count)
	{
		static const auto s_map = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		static std::map<uint32_t, std::pair<int, char*>> s_seen; // by object, with its file: a number can be used again
		for (const auto& [id, object] : s_objects)
		{
			if (address < object.address || address + count * sizeof(uint32_t) > object.address + object.size)
			{
				continue;
			}
			auto& [file, seen] = s_seen[id];
			if (!seen || file != object.memory)
			{
				file = object.memory;
				seen = static_cast<char*>(s_map(nullptr, object.size, PROT_READ, MAP_SHARED, object.memory, 0));
			}
			return reinterpret_cast<const uint32_t*>(seen + (address - object.address));
		}
		// The oldest drivers have their memory at the same address for the chip as for the processor, which is a high
		// one
		const int kFirstOfProcessor = 40;
		return address >> kFirstOfProcessor ? reinterpret_cast<const uint32_t*>(address) : nullptr;
	}

	// Some orders are given in groups, which count from the next draw on until another takes the group's place.
	struct Group
	{
		uint64_t address;
		uint32_t count;
		bool isNew;
	};

	std::map<uint32_t, Group> s_groups;

	void FollowOrders(uint64_t address, uint64_t count, int depth = 0);

	void TellDrawOfAdreno()
	{
		for (auto& [id, group] : s_groups)
		{
			if (group.isNew)
			{
				group.isNew = false;
				FollowOrders(group.address, group.count, 1);
			}
		}
		// (the newer numbers are 0x43 for a 7xx and 0x44 for an 8xx)
		const uint32_t kNewest = 0x44, number = uint32_t(Number("FAKE_CHIP", 0x43050a01)) >> 24;
		const uint32_t generation = number == kNewest ? 8 : number;
		const auto is = [&](uint32_t old, uint32_t usual, uint32_t newest)
		{
			return s_registers[generation == 5 ? old : generation == 8 ? newest : usual];
		};
		const uint32_t scissorEnd = is(0xe0ab, 0x80b1, 0x8241);
		TellRegisters((scissorEnd & 0x3fff) + 1, s_registers);
		if (generation == 5)
		{
			TellDraw("adreno5", (scissorEnd & 0x3fff) + 1,
				{s_registers[0xe1b1], s_registers[0xe1c0], s_registers[0xe1c6], s_registers[0xe090],
					s_registers[0xe095], s_registers[0xe1b0]});
			return;
		}
		TellDraw("adreno", (scissorEnd & 0x3fff) + 1,
			{s_registers[0x8871], s_registers[0x8880], s_registers[0x8887], s_registers[0x8888], s_registers[0x8889],
				is(0, 0x8090, 0x8209), is(0, 0x8095, 0x808a), s_registers[0x8870]});
	}

	void FollowOrders(uint64_t address, uint64_t count, int depth)
	{
		enum
		{
			kSetRegisters = 4, // (the kinds of head)
			kOther = 7,
			kDrawOnly = 0x24, // (and the other draws)
			kDrawIndirect = 0x28,
			kDrawIndexedIndirect = 0x29,
			kDrawManyIndirect = 0x2a,
			kDraw = 0x38,
			kMore = 0x3f,
			kMoreAhead = 0x37,
			kMoreInstead = 0x57,
			kSetGroups = 0x43,
			kSetPairs = 0x5c
		};

		const int kDeepest = 6;
		const uint32_t* words = count ? WordsAt(address, count) : nullptr;
		if (!words || depth > kDeepest)
		{
			return;
		}
		for (const uint32_t* const end = words + count; words < end;)
		{
			const uint32_t head = *words++;
			if (head >> 28 == kSetRegisters)
			{
				const uint32_t first = head >> 8 & 0x3ffff, many = head & 0x7f;
				for (uint32_t i = 0; i < many && words + i < end; ++i)
				{
					s_registers[first + i] = words[i];
				}
				words += many;
				continue;
			}
			if (head >> 28 != kOther)
			{
				continue;
			}
			const uint32_t size = head & 0x3fff;
			const auto placeAt = [&](uint32_t index)
			{
				return words[index] | uint64_t(words[index + 1]) << 32;
			};
			switch (head >> 16 & 0x7f)
			{
			case kDrawOnly:
			case kDrawIndirect:
			case kDrawIndexedIndirect:
			case kDrawManyIndirect:
			case kDraw:
				TellDrawOfAdreno();
				break;
			case kMore:
			case kMoreAhead:
			case kMoreInstead:
				FollowOrders(placeAt(0), words[2] & 0xfffff, depth + 1);
				break;
			case kSetGroups: // each: how many words and which group, where
				for (uint32_t i = 0; i + 2 < size; i += 3)
				{
					const uint32_t about = words[i], id = about >> 24 & 0x3f;
					const bool isOff = about >> 17 & 1, areAllOff = about >> 18 & 1;
					if (areAllOff)
					{
						s_groups.clear();
					}
					if (!isOff && !areAllOff)
					{
						s_groups[id] = {placeAt(i + 1), about & 0xffff, true};
					}
				}
				break;
			case kSetPairs: // which one, and what goes in it
				for (uint32_t i = 0; i + 1 < size; i += 2)
				{
					s_registers[words[i]] = words[i + 1];
				}
				break;
			}
			words += size;
		}
	}

	// Of a call to the kernel with work: a list of pieces, each with where it is and its size in bytes
	void FollowWork(const char* list, uint32_t step, uint32_t count)
	{
		for (uint32_t i = 0; IsAskedForDraws() && i < count; ++i, list += step)
		{
			const uint64_t* const piece = reinterpret_cast<const uint64_t*>(list);
			FollowOrders(piece[1], piece[2] / sizeof(uint32_t));
		}
	}
} // namespace
