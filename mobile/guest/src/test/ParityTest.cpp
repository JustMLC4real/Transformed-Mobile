// A picture test for the port's shortcuts in drawing (SlSceneShortcuts.h): the same frame, drawn in several ways.
//
// SART_PARITY=<update>,<update>,...  60 Hz updates, counted from the one racing began in. At each of them the world is
//                                    held still: no ticks run and no time passes for what is drawn. The frame is then
//                                    drawn in each of the ways and saved, and the race goes on.
// SART_PARITY_FROM=start             counts from the game's first update instead: for the menus.
// SART_PARITY_WAYS=<n>,<n>,...       each a sum of SlSceneShortcut values to leave out, or "all". Unset: "0,all", the
//                                    port's way and the original's.
// SART_PARITY_FIND=1                 finds what a track's list of things to see hides wrongly (dev/android/missing.py): each frame
//                                    with the list and without it, and where those differ also with each half of what it
//                                    hides (SlSceneShortcut::kHalfShift), and with and without it once more.
// SART_PARITY_SETTLE=<frames>        the frames drawn in a way before its picture is saved (45: the lazy copy of the
//                                    scene takes 30 to change its mind).
//
// The pictures are parity/<update>_<way>/frame_000.bmp in the game's folder. After the last one the log says
// "parity: done" and the game ends.
//
// The game's physics give the same race from the update that racing begins in, whatever the frame rate (its own
// "simhash" test, SeApp.cpp). So a picture at an update shows the same moment in every run and on every device.
#include "ParityTest.h"
#include "SlAlwaysDrawn.h"
#include "SlSceneShortcuts.h"
#include "SeCore/Common/SeTickRate.h"
#include "SlRender/PcDx9/SlDisplayCapture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

namespace
{
	const unsigned int kMostMoments = 128;
	const unsigned int kMostWays = 24;
	const unsigned int kRacing = 2; // SeTickRate::g_statRace from the start of the race on

	struct Test
	{
		unsigned int moments[kMostMoments]; // in rising order
		unsigned int momentCount;
		unsigned int ways[kMostWays];
		unsigned int wayCount;
		unsigned int settleFrames;
		unsigned int leftOutOtherwise; // between the moments
		bool countsFromStart;          // and not from the start of a race
		bool finds;                    // what a track's list hides wrongly

		bool isRacing;
		unsigned int updates; // since racing began
		unsigned int moment;  // the next one, or the one that is held now
		bool holdsWorld;
		unsigned int way;         // the one being drawn
		unsigned int framesInWay; // drawn so far
		bool isSaving;            // its picture has been asked for
		bool isWarm;              // the first picture of a run comes out black: one has been taken to throw away
	};

	unsigned int ReadList(const char* text, unsigned int* values, unsigned int most)
	{
		unsigned int count = 0;
		while (text != 0 && *text != 0 && count < most)
		{
			const bool isAll = strncmp(text, "all", 3) == 0;
			values[count++] = isAll ? SlSceneShortcut::kAll : static_cast<unsigned int>(strtoul(text, 0, 0));
			text = strchr(text, ',');
			text = text != 0 ? text + 1 : 0;
		}
		return count;
	}

	// 0: SART_PARITY is not set.
	Test* TheTest()
	{
		static Test s_test;
		static bool s_isRead = false;
		if (!s_isRead)
		{
			s_isRead = true;
			s_test.momentCount = ReadList(getenv("SART_PARITY"), s_test.moments, kMostMoments);
			s_test.wayCount = ReadList(getenv("SART_PARITY_WAYS"), s_test.ways, kMostWays);
			if (s_test.wayCount == 0)
			{
				s_test.ways[0] = 0;
				s_test.ways[1] = SlSceneShortcut::kAll;
				s_test.wayCount = 2;
			}
			const char* const settle = getenv("SART_PARITY_SETTLE");
			s_test.settleFrames = settle != 0 ? static_cast<unsigned int>(atoi(settle)) : 45;
			s_test.leftOutOtherwise = SlSceneShortcut::LeftOut();
			const char* const from = getenv("SART_PARITY_FROM");
			s_test.countsFromStart = from != 0 && strcmp(from, "start") == 0;
			s_test.finds = getenv("SART_PARITY_FIND") != 0;
			if (s_test.finds)
			{
				s_test.ways[0] = 0;
				s_test.ways[1] = SlSceneShortcut::kVisibilityList;
			}
		}
		return s_test.momentCount != 0 ? &s_test : 0;
	}

	void Say(const char* what, const Test& test)
	{
		char text[96];
		snprintf(
			text, sizeof(text), "parity: update %u way %u %s\n", test.moments[test.moment], test.ways[test.way], what);
		OutputDebugStringA(text);
	}

	void BeginWay(Test& test, unsigned int way)
	{
		test.way = way;
		test.framesInWay = 0;
		test.isSaving = false;
		SlSceneShortcut::LeaveOut(test.ways[way]);
	}

	void SavePicture(Test& test)
	{
		char folder[64];
		CreateDirectoryA("parity", 0);
		snprintf(folder, sizeof(folder), "parity\\%u_%u", test.moments[test.moment], test.ways[test.way]);
		SlDisplay_CaptureBegin(test.isWarm ? folder : "parity\\first", 1);
		test.isSaving = true;
	}

	// How many pixels are not the same in the moment's first two ways.
	unsigned int Difference(const Test& test)
	{
		const unsigned int kHeader = 54;
		const int kSeen = 16; // of 255
		FILE* files[2];
		for (unsigned int i = 0; i < 2; ++i)
		{
			char name[64];
			snprintf(name, sizeof(name), "parity\\%u_%u\\frame_000.bmp", test.moments[test.moment], test.ways[i]);
			files[i] = fopen(name, "rb");
		}
		unsigned int different = 0;
		if (files[0] != 0 && files[1] != 0)
		{
			fseek(files[0], kHeader, SEEK_SET);
			fseek(files[1], kHeader, SEEK_SET);
			unsigned char a[3 * 256], b[3 * 256];
			while (fread(a, 1, sizeof(a), files[0]) == sizeof(a) && fread(b, 1, sizeof(b), files[1]) == sizeof(b))
			{
				for (unsigned int i = 0; i < sizeof(a); i += 3)
				{
					different += abs(a[i] - b[i]) > kSeen || abs(a[i + 1] - b[i + 1]) > kSeen || abs(a[i + 2] - b[i + 2]) > kSeen;
				}
			}
		}
		for (unsigned int i = 0; i < 2; ++i)
		{
			if (files[i] != 0)
			{
				fclose(files[i]);
			}
		}
		return different;
	}

	// The ways after the first two: none when those are as good as the same.
	void AddHalves(Test& test)
	{
		test.wayCount = 2;
		const unsigned int kFewestPixels = 40; // (as in dev/android/missing.py)
		if (Difference(test) < kFewestPixels)
		{
			return;
		}
		const unsigned int kAgain = 1u << 5; // (stands for nothing, so that the pictures have names of their own)
		for (unsigned int bit = 0; SlAlwaysDrawn::AskedFor() >> bit != 0; ++bit)
		{
			test.ways[test.wayCount++] = SlSceneShortcut::kVisibilityList | (bit + 1) << SlSceneShortcut::kHalfShift;
		}
		test.ways[test.wayCount++] = kAgain;
		test.ways[test.wayCount++] = SlSceneShortcut::kVisibilityList | kAgain;
	}

	void LetWorldGo(Test& test)
	{
		SlSceneShortcut::LeaveOut(test.leftOutOtherwise);
		test.holdsWorld = false;
		++test.moment;
		if (test.moment == test.momentCount)
		{
			OutputDebugStringA("parity: done\n");
			ExitProcess(0);
		}
	}
} // namespace

void ParityTest_AfterUpdate()
{
	Test* const test = TheTest();
	if (test == 0 || test->moment == test->momentCount)
	{
		return;
	}
	if (!test->isRacing)
	{
		if (!test->countsFromStart && SeTickRate::g_statRace < kRacing)
		{
			return;
		}
		test->isRacing = true;
	}
	else
	{
		++test->updates;
	}
	if (test->updates >= test->moments[test->moment])
	{
		test->holdsWorld = true;
		BeginWay(*test, 0);
	}
}

bool ParityTest_HoldsWorld()
{
	const Test* const test = TheTest();
	return test != 0 && test->holdsWorld;
}

void ParityTest_BeforeFrame()
{
	Test* const test = TheTest();
	if (test == 0 || !test->holdsWorld)
	{
		return;
	}
	++test->framesInWay;
	if (!test->isSaving)
	{
		if (test->framesInWay >= test->settleFrames && SlDisplay_CaptureBusy() == 0)
		{
			SavePicture(*test);
		}
		return;
	}
	if (SlDisplay_CaptureBusy() != 0)
	{
		return;
	}
	if (!test->isWarm)
	{
		test->isWarm = true;
		test->isSaving = false; // the same way again, now for its real picture
		return;
	}
	Say("saved", *test);
	if (test->finds && test->way == 1)
	{
		AddHalves(*test);
	}
	if (test->way + 1 < test->wayCount)
	{
		BeginWay(*test, test->way + 1);
	}
	else
	{
		LetWorldGo(*test);
	}
}
