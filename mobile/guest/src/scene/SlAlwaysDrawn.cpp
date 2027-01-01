// See SlAlwaysDrawn.h. The things are found with dev/android/missing.py, which lets the game leave out the whole list
// (SlSceneShortcut::kVisibilityList) and then half of what it still hides, each time another half: which of those pictures
// a thing is in tells its number.
#include "SlAlwaysDrawn.h"
#include "SlModel/Common/SlModelLibrary.h"
#include "SlModel/Common/SlPvsData.h"
#include "SlSceneShortcuts.h"
#include <stdio.h>
#include <windows.h>

namespace
{
	const unsigned int kObject = 0xFFFFFFFF; // Thing::model of an animated object or a light

	struct Thing
	{
		unsigned int track; // the hash of the name of its list
		unsigned int model; // the hash of its name; the parts of a track have the same names on every track
		unsigned int command;
		unsigned int number;
	};

	enum Track : unsigned int
	{
		kOceanView = 0xdccd3683,
		kSambaStudios = 0xd48dbd16,
		kTempleTrouble = 0x69caf2d6,
		kSeasonalShrines = 0xed15aee0,
		kDreamValley = 0x69f5311f,
		kGraffitiCity = 0x2582770c,
		kRaceOfAges = 0x4e1f9868,
		kShibuyaDowntown = 0x59099973,
		kOutrunBay = 0xa63b7ec9
	};

	// The things of a track stand together.
	const Thing kThings[] = {
		{kOceanView, 0x5ee4573c, 0xdd0, 0}, // the rainbow
		{kOceanView, 0xce1b7c4b, 0x0, 0},   // the water under the cliffs
		{kOceanView, kObject, 0x0, 138},
		{kOceanView, 0xf053eaa0, 0x1ac, 129},
		{kOceanView, 0xf053eaa0, 0x164, 51},
		{kOceanView, 0xf053eaa0, 0x164, 20},
		{kOceanView, 0xf053eaa0, 0x164, 242},
		{kOceanView, 0xf053eaa0, 0x1ac, 263},
		{kOceanView, 0x5ee4573c, 0xc7c, 11},

		{kSambaStudios, 0x6f46d78a, 0x1e4, 0}, // the ceiling of the tunnel after the start
		{kSambaStudios, 0x5ee4573c, 0x50, 81},

		{kTempleTrouble, 0x5ee4573c, 0x868, 0},
		{kTempleTrouble, 0xf053eaa0, 0x98, 39},
		{kTempleTrouble, 0xf053eaa0, 0xe0, 1},
		{kTempleTrouble, kObject, 0x0, 277},
		{kTempleTrouble, 0x52b91f04, 0x134, 0},

		{kSeasonalShrines, 0x92d664a5, 0x11ac, 0}, // the trees in the distance
		{kSeasonalShrines, 0x0d21da68, 0x108, 0},
		{kSeasonalShrines, 0x0d21da68, 0x134, 0},
		{kSeasonalShrines, 0x5ee4573c, 0xc04, 0},
		{kSeasonalShrines, 0x396de49d, 0x1b8, 0},
		{kSeasonalShrines, 0xf053eaa0, 0x12c8, 0}, // the grass beside the road

		{kDreamValley, 0x31e28345, 0x108, 0}, // hills
		{kDreamValley, 0x31e28345, 0xdc, 0},
		{kDreamValley, 0xf053eaa0, 0x1cb8, 0},
		{kDreamValley, 0x5ee4573c, 0x15f8, 0},
		{kDreamValley, 0xf053eaa0, 0xdc3c, 642},
		{kDreamValley, 0x5ee4573c, 0x8, 4},
		{kDreamValley, 0xf053eaa0, 0xdc3c, 298},
		{kDreamValley, 0x5ee4573c, 0x1f20, 1},
		{kDreamValley, 0xf053eaa0, 0xdb70, 0},
		{kDreamValley, 0x5ee4573c, 0x750, 19},
		{kDreamValley, 0x5ee4573c, 0x750, 40},
		{kDreamValley, 0x5ee4573c, 0x8b8, 0},
		{kDreamValley, 0x31e28345, 0x84, 0},
		{kDreamValley, 0x5ee4573c, 0x50, 43},
		{kDreamValley, 0x5ee4573c, 0x17a8, 0},
		{kDreamValley, 0x5ee4573c, 0x2134, 6},
		{kDreamValley, 0x5ee4573c, 0x1b38, 40},
		{kDreamValley, 0x5ee4573c, 0x8, 6},
		{kDreamValley, 0x5ee4573c, 0x1908, 0},

		{kGraffitiCity, 0x5ee4573c, 0x3474, 0}, // a wall behind the building site
		{kGraffitiCity, 0xf053eaa0, 0x5e8, 126},
		{kGraffitiCity, 0x5ee4573c, 0x2964, 0},
		{kGraffitiCity, 0xf053eaa0, 0x5e8, 139},
		{kGraffitiCity, 0xf053eaa0, 0x558, 0},
		{kGraffitiCity, 0xf053eaa0, 0x510, 6},
		{kGraffitiCity, 0xf053eaa0, 0xb24, 26},
		{kGraffitiCity, 0xf053eaa0, 0xb24, 38},
		{kGraffitiCity, 0xf053eaa0, 0xb24, 64},
		{kGraffitiCity, 0xf053eaa0, 0xfcc, 50},
		{kGraffitiCity, 0x5ee4573c, 0x2720, 2}, // the floor of the building site
		{kGraffitiCity, 0x5ee4573c, 0x3448, 0},

		{kRaceOfAges, 0x5ee4573c, 0x1a04, 0}, // the sky
		{kRaceOfAges, 0x5ee4573c, 0xa64, 14},
		{kRaceOfAges, 0x5ee4573c, 0x294, 2},
		{kRaceOfAges, 0x5ee4573c, 0x294, 0},
		{kRaceOfAges, 0x5ee4573c, 0xc0c, 12},
		{kRaceOfAges, 0x5ee4573c, 0x11ec, 0},

		{kShibuyaDowntown, 0x5ee4573c, 0x1054, 0},
		{kShibuyaDowntown, 0x5ee4573c, 0x8f0, 2},
		{kShibuyaDowntown, 0x5ee4573c, 0x4cf0, 0},
		{kShibuyaDowntown, 0x5ee4573c, 0x868, 3},
		{kShibuyaDowntown, 0x5ee4573c, 0xde90, 8},
		{kShibuyaDowntown, 0x5ee4573c, 0xde90, 11},
		{kShibuyaDowntown, 0x5ee4573c, 0xde90, 1},

		{kOutrunBay, kObject, 0x0, 105}, // sailing boats; the first three are seen from the start line
		{kOutrunBay, kObject, 0x0, 106},
		{kOutrunBay, kObject, 0x0, 107},
		{kOutrunBay, kObject, 0x0, 109},
		{kOutrunBay, kObject, 0x0, 110},
	};
	const unsigned int kThingCount = sizeof(kThings) / sizeof(kThings[0]);

	bool IsSame(const Thing& a, const Thing& b)
	{
		return a.command == b.command && a.number == b.number && a.model == b.model && a.track == b.track;
	}

	// Where the things of a track begin (kThingCount: it has none). Asked for a thousand times a frame, so it is kept.
	unsigned int FirstOf(unsigned int track)
	{
		static unsigned int s_track;
		static unsigned int s_first = kThingCount;
		if (track != s_track)
		{
			unsigned int first = 0;
			while (first < kThingCount && kThings[first].track != track)
			{
				++first;
			}
			s_first = first;
			s_track = track;
		}
		return s_first;
	}

	// ---- the test: everything that is hidden gets a number, in the order in which it is met

	const unsigned int kMostAsked = 1u << 14;
	const unsigned int kPlaces = 1u << 16; // of the table that finds them again
	Thing s_asked[kMostAsked];
	unsigned short s_places[kPlaces]; // the number + 1; 0: free
	unsigned int s_askedCount;

	unsigned int NumberOf(const Thing& thing)
	{
		unsigned int place = (thing.model ^ thing.command * 2654435761u ^ thing.number * 40503u) >> 7;
		for (;; ++place)
		{
			place &= kPlaces - 1;
			if (s_places[place] == 0)
			{
				break;
			}
			if (IsSame(s_asked[s_places[place] - 1], thing))
			{
				return s_places[place] - 1;
			}
		}
		if (s_askedCount == kMostAsked)
		{
			return 0;
		}
		s_asked[s_askedCount] = thing;
		s_places[place] = static_cast<unsigned short>(++s_askedCount);
		char text[96];
		snprintf(text, sizeof(text), "hidden: %u is %08x %08x %x %u\n", s_askedCount - 1, thing.track, thing.model, thing.command,
			thing.number);
		OutputDebugStringA(text);
		return s_askedCount - 1;
	}

	bool IsDrawn(const Thing& thing)
	{
		const bool isMended = SlSceneShortcut::IsTaken(SlSceneShortcut::kListMended);
		for (unsigned int i = FirstOf(thing.track); isMended && i < kThingCount && kThings[i].track == thing.track; ++i)
		{
			if (IsSame(kThings[i], thing))
			{
				return true;
			}
		}
		if (!SlSceneShortcut::IsTaken(SlSceneShortcut::kVisibilityList))
		{
			const unsigned int number = NumberOf(thing);
			const unsigned int half = SlSceneShortcut::LeftOut() >> SlSceneShortcut::kHalfShift;
			return half == 0 || (number >> (half - 1) & 1) != 0;
		}
		return false;
	}
} // namespace

bool SlAlwaysDrawn::IsPart(unsigned int model, unsigned int command, unsigned int instance)
{
	return SlModelLibrary::m_pActivePvs != 0 && IsDrawn({SlModelLibrary::m_pActivePvs->m_nameHash, model, command, instance});
}

bool SlAlwaysDrawn::IsObject(unsigned int number)
{
	return SlModelLibrary::m_pActivePvs != 0 && IsDrawn({SlModelLibrary::m_pActivePvs->m_nameHash, kObject, 0, number});
}

unsigned int SlAlwaysDrawn::AskedFor()
{
	return s_askedCount;
}
