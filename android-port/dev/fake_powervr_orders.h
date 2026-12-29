// The orders for a PowerVR that isn't there: a stream of blocks, of which some say where the settings are that change.
// They are followed only to know the settings of each draw, for dev/driver_states.py.
//
// The settings are those of Mesa's src/imagination/csbgen/rogue/ppp.xml.
#pragma once
#include "fake_chip.h"

namespace
{
	struct Seen
	{
		uint64_t address, size;
		int memory;
		const char* place;
	};

	std::vector<Seen> s_seen; // what the chip sees

	void LetChipSee(uint64_t address, uint64_t size, int memory)
	{
		s_seen.push_back({address, size, memory, nullptr});
	}

	const uint32_t* WordsAt(uint64_t address, uint64_t count)
	{
		static const auto s_map = Real<void* (*)(void*, size_t, int, int, int, off64_t)>("mmap64");
		for (size_t i = s_seen.size(); i-- > 0;) // (the newest counts)
		{
			Seen& it = s_seen[i];
			if (address < it.address || address + count * sizeof(uint32_t) > it.address + it.size)
			{
				continue;
			}
			if (!it.place)
			{
				void* const place = s_map(nullptr, it.size, PROT_READ, MAP_SHARED, it.memory, 0);
				it.place = place == MAP_FAILED ? nullptr : static_cast<const char*>(place);
			}
			return it.place ? reinterpret_cast<const uint32_t*>(it.place + (address - it.address)) : nullptr;
		}
		return nullptr;
	}

	// The settings of a draw, in the order in which they come. A list has only those that change.
	enum Word
	{
		kControl,
		kFrontA,
		kFrontB,
		kBackA,
		kBackB,
		kIndices,
		kProgram,                 // four words, and three times one for what goes in it
		kClip = kProgram + 4 + 3, // two words
		kViewport = kClip + 2,    // six words
		kClamp = kViewport + 6,
		kOutputs,
		kVarying, // three words
		kSides = kVarying + 3,
		kWords
	};

	uint32_t s_settings[kWords];

	void TakeSettings(uint64_t address, uint32_t count)
	{
		const uint32_t* words = WordsAt(address, count);
		if (!words)
		{
			return;
		}
		const uint32_t* const end = words + count;
		const uint32_t has = *words++;
		const auto take = [&](unsigned bit, unsigned first, unsigned many)
		{
			for (unsigned i = 0; has >> bit & 1 && i < many && words < end; ++i)
			{
				s_settings[first + i] = *words++;
			}
		};
		for (unsigned i = 0; i <= kIndices; ++i)
		{
			take(i, i, 1);
		}
		take(6, kProgram, 4);
		for (unsigned i = 0; i < 3; ++i)
		{
			take(7 + i, kProgram + 4 + i, 1);
		}
		take(10, kClip, 2);
		take(11, kViewport, 6);
		take(16, kClamp, 1);
		take(17, kOutputs, 1);
		for (unsigned i = 0; i < 3; ++i)
		{
			take(18 + i, kVarying + i, 1);
		}
		take(21, kSides, 1);
	}

	// The stream of a chip such as the BXM-8-256 isn't described anywhere. What is known of it was found by looking at
	// what the driver writes for known settings: blocks that begin with these numbers.
	enum Block : uint32_t
	{
		kSlope = 0x07000000,    // how far depth is moved: the most, by its slope
		kScissor = 0x09000000,  // where it begins and ends, sideways and then downwards
		kSettings = 0x0a000000, // where the settings are, and how many
	};

	// The stream lies in memory of its own kind. The width of the scissor tells which draw it is; the settings come
	// after it.
	void FollowWork()
	{
		const uint64_t kFirst = 0xeb00000000, kLast = 0xec00000000;
		const uint32_t kWholeWidth = 1024; // (of the picture, not of a draw)
		uint32_t width = 0;
		float slope = 0;
		const auto tell = [&]
		{
			std::vector<uint32_t> words(s_settings, s_settings + kWords);
			words.resize(words.size() + 1);
			memcpy(&words.back(), &slope, sizeof slope);
			TellDraw("powervr", width, words);
		};
		for (size_t part = 0; IsAskedForDraws() && part < s_seen.size(); ++part)
		{
			const Seen& it = s_seen[part];
			const size_t count = it.size / sizeof(uint32_t);
			const uint32_t* const words =
				it.address >= kFirst && it.address < kLast ? WordsAt(it.address, count) : nullptr;
			for (size_t i = 0; words && i + 3 < count; ++i)
			{
				const uint32_t end = words[i + 1] >> 16;
				if (words[i] == kScissor && !(words[i + 1] & 0xffff) && end && end < kWholeWidth)
				{
					if (width)
					{
						tell();
					}
					width = end;
				}
				else if (words[i] == kSlope)
				{
					memcpy(&slope, &words[i + 2], sizeof slope);
				}
				else if (words[i] == kSettings)
				{
					const uint64_t place = (uint64_t(words[i + 2] & 255) << 32 | words[i + 1]) * sizeof(uint32_t);
					TakeSettings(place, words[i + 2] >> 14 & 255);
				}
			}
		}
		if (width)
		{
			tell();
		}
	}
} // namespace
