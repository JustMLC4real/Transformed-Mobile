#include "HudOverlay.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include "TouchMode.h"
#include "HudRequests.h"
#include "SiffLoader.h"
#include "FontManager.h"
#include "ObjectDefManager.h"
#include "SceneManager.h"
#include "ScreenFile.h"
#include "Libraries/DataConvert/Common/DataConvert.h"
#include "Libraries/SeSumoTool/SumoToolEm/ST_EmSumoToolManager.h"
#include "Libraries/Race/Source/GenHashTable_TextHashes.h"

namespace HudOverlay
{
	const Siff::Object::TableEntry* FindEntry(const Siff::Object::Header* library, unsigned int id)
	{
		if (library->m_count == 0)
		{
			return 0;
		}
		const unsigned int slot = (library->m_pDisplacements[id % library->m_count] ^ id) % library->m_count;
		const Siff::Object::TableEntry* const entry = &library->m_pEntries[slot];
		return entry->m_id == id ? entry : 0;
	}

	namespace
	{
		bool s_isUsed = true;
		const SiffLoadSet* s_pHudLoadSet;  // the one with the race HUD

		// how a part of the file hangs in the screen
		enum Side
		{
			kSide_Left = -1,
			kSide_Right = 1,
			kSide_WholeScreen = 2,
			kSide_AsWideAsScreen = 3,
			kSide_ComesIn = 4,  // from beyond the screen's edge, to its second key frame's place
			kSide_ComesInLeft = 5  // the same, and hangs from the left
		};

		struct State
		{
			std::vector<char> m_file;  // as read, in this build's layouts; empty without one
			std::vector<unsigned int> m_pointers;  // the places of its pointers, which are places in it
			std::vector<char> m_live;  // the copy in use
			SiffLoadSet* m_pLoadSet;  // that it is in, or 0
			bool m_read;
			bool m_fontsIn;
			bool m_inFront;
		};

		// The parts of the race HUD (HUD_1PLAYER_P1) and the screen's edges that each hangs from: left -1, right 1, neither 0; top
		// -1, bottom 1. On a screen of another shape than 16:9 they go to those edges, and slide out over them.
		struct Edge
		{
			unsigned int m_id;
			int m_across;
			int m_down;
		};

		const unsigned int kPlaceGroup = 0x1162C9AE;

		const Edge kEdges[] =
		{
			{ 0x03D3FD72, -1, -1 },  // BATTLE_RACE
			{ kPlaceGroup, -1, -1 },  // POS_GROUP
			{ 0xFB685D53, -1, -1 },  // POS_GROUP_RING
			{ 0x93AA63F9, -1, -1 },  // LAP_GROUP
			{ 0x48B1DA0B, -1, -1 },
			{ 0x5618A2FB, -1, -1 },  // PLAYER_LIFE_BAR
			{ 0x98190336, -1, -1 },  // SHINOBI_DRC
			{ 0x9AF3724E, -1, -1 },  // ARENA_DROPLET
			{ 0xA8B90A40, -1, -1 },  // CAPTURE_THE_CHAO
			{ 0x2FE8C99A, -1, -1 },  // FLARE_01
			{ 0x4B0EF48A, -1, -1 },  // TIME_ATTACK_WT
			{ 0x30B707EB, -1, 1 },  // MAP_STATIC_GROUP
			{ 0xA088B96D, -1, 1 },  // VERSUS_GAUGE
			{ 0x37A3BD57, 1, -1 },  // WEAPON_V2
			{ 0xCF0027FA, 1, -1 },  // MOD_GROUP
			{ 0xD2C7A6E6, 1, -1 },  // POWERUP_TOP_GROUP_SWITCH
			{ 0xE76811EB, 1, -1 },
			{ 0xF42930CB, 1, -1 },
			{ 0xFCBB01D4, 1, -1 },  // STARBAR_V2
			{ 0x2B7F60E8, 1, 0 },
			{ 0x9D4A3A93, 1, 0 },  // SCORING_GROUP_MAIN
			{ 0xDE5273C3, 1, 0 },  // MISSION_POP_UP_BOX
			{ 0x227FA704, 0, -1 },  // LAP_FINAL
			{ 0x3B826EE4, 0, -1 },  // WRONG_WAY
			{ 0x3E391DCE, 0, -1 },  // TIMER_CENTRAL_GOLDEN_AXE
			{ 0x769CA870, 0, -1 },  // TIME_ATTACK: the running time; its best time is a part of it, and goes to the left
			{ 0x871C7A12, -1, 0 },  // PERSONAL_BEST_TIME
			{ 0x14356116, -1, 0 },  // PB_ICON
			{ 0xDE40B9A0, -1, 0 },  // BACK_1, behind that icon
			{ 0x28B6004C, -1, 0 },  // PERSONAL_BEST_TIME_HEADER
			{ 0x721C3FFF, 0, -1 },  // DRIFT_TIMER
			{ 0xD0A7BA39, 0, -1 },  // LAPS
			{ 0xE29422E1, 0, -1 },  // TIMER_CENTRAL
			{ 0xF6485DC5, 0, -1 },  // VERSES_NUMBERS
			{ 0x9E78F0D4, 0, -1 },  // ENEMY_HEALTH
			{ 0xED7734FB, 0, -1 },  // STAR_MAIN_TEXT_GROUP
			{ 0x28C072EA, 0, 1 },  // NEW_WARNING_INDICATOR
			{ 0x7C5B507E, -1, 1 },  // MINI_MAP_GROUP
		};
		const unsigned int kEdgeCount = sizeof(kEdges) / sizeof(kEdges[0]);
		const unsigned int kVersusGauge = 0xA088B96D;  // (hangs from the top in the iOS version)

		const Edge* FindEdge(unsigned int id)
		{
			for (unsigned int i = 0; i < kEdgeCount; ++i)
			{
				if (kEdges[i].m_id == id)
				{
					return &kEdges[i];
				}
			}
			return 0;
		}

		// the name of an object's key frame list: a group begins with it, a text or a picture has two other names first
		unsigned int GetKeyFrameList(const Siff::Object::TableEntry* entry)
		{
			const unsigned int kGroup = 0x504F5247;  // 'GROP'
			const unsigned int kOrderedGroup = 0x44524F47;  // 'GORD'
			const unsigned int* const data = static_cast<const unsigned int*>(entry->m_pData);
			return entry->m_type == kGroup || entry->m_type == kOrderedGroup ? data[0] : data[2];
		}

		void Shift(CKeyFrameEntry& frames, float across, float down)
		{
			for (unsigned int i = 0; i < frames.m_count; ++i)
			{
				frames.m_pFrames[i].m_x += across;
				frames.m_pFrames[i].m_y += down;
			}
		}

		// the Windows version's own parts, as its library comes in (the key frames are the file's, read anew with it; should they
		// still be the ones that were moved, they stay)
		void MoveToEdges(const Siff::Object::Header* library, SiffLoadSet* loadSet)
		{
			static CKeyFrameEntry* s_moved[kEdgeCount];
			static float s_first[kEdgeCount][2];
			const SiffScreenFit::Fit fit = SiffScreenFit::Current();
			for (unsigned int i = 0; i < kEdgeCount && !fit.None(); ++i)
			{
				const Siff::Object::TableEntry* const entry = FindEntry(library, kEdges[i].m_id);
				CKeyFrameEntry* const frames = entry != 0 ? loadSet->m_keyFrames.GetKeyFrameEntry(GetKeyFrameList(entry)) : 0;
				if (frames == 0 || frames->m_count == 0 ||
					(s_moved[i] == frames && s_first[i][0] == frames->m_pFrames[0].m_x && s_first[i][1] == frames->m_pFrames[0].m_y))
				{
					continue;
				}
				Shift(*frames, EdgeShift(kEdges[i].m_across, fit.m_x), EdgeShift(kEdges[i].m_down, fit.m_y));
				s_moved[i] = frames;
				s_first[i][0] = frames->m_pFrames[0].m_x;
				s_first[i][1] = frames->m_pFrames[0].m_y;
			}
		}

		State& Get(int screen)
		{
			static State s_states[kScreenCount] = {};
			return s_states[screen];
		}

		// a fresh copy of the file, with its addresses set
		void MakeLive(State& state)
		{
			state.m_live = state.m_file;
			for (const unsigned int place : state.m_pointers)
			{
				char*& pointer = *reinterpret_cast<char**>(&state.m_live[place]);
				pointer = &state.m_live[0] + reinterpret_cast<size_t>(pointer);
			}
		}

		void Read(State& state, int screen)
		{
			if (state.m_read)
			{
				return;
			}
			state.m_read = true;
			if (!TouchMode::IsMobile())
			{
				return;
			}
			FILE* const file = fopen(screen == kScreen_Race ? "hud_ios.bin" : "intro_ios.bin", "rb");
			if (file == 0)
			{
				OutputDebugStringA(screen == kScreen_Race ? "hud_ios.bin is missing: the race HUD keeps the Windows look\n" :
					"intro_ios.bin is missing: the track's introduction keeps the Windows look\n");
				return;
			}
			fseek(file, 0, SEEK_END);
			const unsigned int size = static_cast<unsigned int>(ftell(file));
			fseek(file, 0, SEEK_SET);
			char* const data = new char[size];
			const bool whole = size > 2 * sizeof(unsigned int) && fread(data, 1, size, file) == size && memcmp(data, "HIOS", 4) == 0 &&
				memcmp(data + 4, &size, sizeof(size)) == 0;
			fclose(file);
			if (!whole)
			{
				OutputDebugStringA("hud_ios.bin or intro_ios.bin is damaged: the Windows look stays\n");
				delete[] data;
				return;
			}
			DataConvert::Failure failure;
			if (!DataConvert::ConvertScreenFile(data, size, state.m_file, state.m_pointers, failure))
			{
				char text[160];
				sprintf_s(text, "hud_ios.bin or intro_ios.bin: %s at %x: the Windows look stays\n",
					DataConvert::GetErrorText(failure.m_error), failure.m_offset);
				OutputDebugStringA(text);
				state.m_file.clear();
			}
			delete[] data;
			MakeLive(state);
		}

		const ScreenFile::Header& Head(const State& state)
		{
			return *reinterpret_cast<const ScreenFile::Header*>(state.m_live.data());
		}

		// the file's objects in front of the Windows version's, or aside
		void PutInFront(State& state, bool inFront)
		{
			if (state.m_pLoadSet == 0 || state.m_inFront == inFront)
			{
				return;
			}
			state.m_inFront = inFront;
			Siff::Object::Header* const library = Head(state).m_pLibrary;
			SiffObjectDefManager& objects = state.m_pLoadSet->m_objectDefs;
			if (inFront)
			{
				objects.RegisterObjectDefLibrary(library, state.m_pLoadSet);
			}
			else
			{
				objects.UnregisterObjectDefLibrary(library);
			}
		}

		void Detach(State& state)
		{
			if (state.m_pLoadSet == 0)
			{
				return;
			}
			PutInFront(state, false);
			if (state.m_fontsIn)
			{
				g_font_manager.UnregisterFontPack(Head(state).m_pFonts);
			}
			state.m_fontsIn = false;
			state.m_pLoadSet = 0;
		}

		// on a screen wider than 16:9 what hangs from its sides goes out with them, as the buttons do
		void MoveRootToSide(CKeyFrameEntry& frames, int side, const SiffScreenFit::Axis& across)
		{
			const float rest = frames.m_count > 1 ? frames.m_pFrames[1].m_x : 0.0f;  // the place it comes in to
			for (unsigned int i = 0; i < frames.m_count; ++i)
			{
				float& x = frames.m_pFrames[i].m_x;
				switch (side)
				{
				case kSide_Left:
					x += SiffScreenFit::First(across);
					break;
				case kSide_Right:
					x += SiffScreenFit::Last(across) - 1.0f;
					break;
				case kSide_AsWideAsScreen:
					x = (x - 0.5f) / across.m_share + 0.5f;
					frames.m_pFrames[i].m_scaleX /= across.m_share;
					break;
				case kSide_ComesIn:
					x = (x - rest) / across.m_share + rest;
					break;
				case kSide_ComesInLeft:
					x = (x - rest) / across.m_share + rest + SiffScreenFit::First(across);
					break;
				}
			}
		}

		// and on a narrower one to its top and bottom
		void MoveToTopAndBottom(const State& state, const SiffScreenFit::Axis& down)
		{
			const ScreenFile::Header& head = Head(state);
			const Siff::Object::Header* const library = head.m_pLibrary;
			for (unsigned int i = 0; i < kEdgeCount; ++i)
			{
				const Siff::Object::TableEntry* const entry = FindEntry(library, kEdges[i].m_id);
				if (entry != 0)
				{
					const unsigned int name = *static_cast<const unsigned int*>(entry->m_pData) - head.m_firstKeyFrame;
					const int side = kEdges[i].m_id == kVersusGauge ? -1 : kEdges[i].m_down;
					Shift(head.m_pKeyFrames[name], 0.0f, EdgeShift(side, down));
				}
			}
		}

		// a load set got an object library: with the race HUD's, the file's objects join it
		void Attach(const Siff::Object::Header* library, SiffLoadSet* loadSet, int screen)
		{
			State& state = Get(screen);
			Read(state, screen);
			if (state.m_file.empty() || FindEntry(library, reinterpret_cast<const ScreenFile::Header*>(&state.m_file[0])->m_mainObject) == 0)
			{
				return;
			}
			if (screen == kScreen_Intro && (Get(kScreen_Race).m_pLoadSet == 0 || !Get(kScreen_Race).m_fontsIn))
			{
				OutputDebugStringA("the track's introduction keeps the Windows look: the race HUD's letters are not in\n");
				return;
			}
			Detach(state);
			MakeLive(state);
			const ScreenFile::Header& head = Head(state);
			const SiffScreenFit::Fit fit = SiffScreenFit::Current();
			for (unsigned int i = 0; i < head.m_rootCount; ++i)
			{
				MoveRootToSide(head.m_pKeyFrames[head.m_pRoots[i].m_keyFrames], head.m_pRoots[i].m_side, fit.m_x);
			}
			if (screen == kScreen_Race)
			{
				MoveToTopAndBottom(state, fit.m_y);
			}
			state.m_pLoadSet = loadSet;
			PutInFront(state, s_isUsed);
		}

		// the object in the file, or 0
		const Siff::Object::TableEntry* FindOwn(unsigned int id, int screen)
		{
			const State& state = Get(screen);
			return state.m_inFront ? FindEntry(Head(state).m_pLibrary, id) : 0;
		}
	}

	void ObjectsLoaded(const Siff::Object::Header* library, SiffLoadSet* loadSet)
	{
		MoveToEdges(library, loadSet);
		if (IsRaceHud(library))
		{
			HudRequests::SetHud(library);
			s_pHudLoadSet = loadSet;
		}
		for (int i = 0; i < kScreenCount; ++i)
		{
			Attach(library, loadSet, i);
		}
	}

	void Use(bool isUsed)
	{
		s_isUsed = isUsed;
		for (int i = 0; i < kScreenCount; ++i)
		{
			PutInFront(Get(i), isUsed);
		}
	}

	bool IsUsed()
	{
		return s_isUsed;
	}

	bool IsRaceHud(const Siff::Object::Header* library)
	{
		return FindEntry(library, kPlaceGroup) != 0;
	}

	void FontsLoaded(SiffLoadSet* loadSet)
	{
		State& state = Get(kScreen_Race);
		if (state.m_pLoadSet == loadSet && loadSet != 0 && !state.m_fontsIn)
		{
			state.m_fontsIn = true;
			g_font_manager.RegisterFontPack(Head(state).m_pFonts, loadSet);
		}
	}

	void Unloaded(const SiffLoadSet* loadSet)
	{
		if (loadSet == s_pHudLoadSet)
		{
			HudRequests::SetHud(0);
			s_pHudLoadSet = 0;
		}
		for (int i = 0; i < kScreenCount; ++i)
		{
			if (Get(i).m_pLoadSet == loadSet)
			{
				Detach(Get(i));
			}
		}
	}

	CKeyFrameEntry* FindKeyFrames(unsigned int hash)
	{
		for (int i = 0; i < kScreenCount; ++i)
		{
			const State& state = Get(i);
			if (state.m_pLoadSet == 0)
			{
				continue;
			}
			const ScreenFile::Header& head = Head(state);
			const unsigned int number = hash - head.m_firstKeyFrame;
			if (hash >= head.m_firstKeyFrame && number < head.m_keyFrameCount)
			{
				return &head.m_pKeyFrames[number];
			}
		}
		return 0;
	}

	bool Has(unsigned int id, int screen)
	{
		return FindOwn(id, screen) != 0;
	}

	void MoveTextFrames(unsigned int id, float across)
	{
		const Siff::Object::TableEntry* const entry = FindOwn(id, kScreen_Race);
		if (entry == 0)
		{
			return;
		}
		CKeyFrameEntry* const frames = FindKeyFrames(GetKeyFrameList(entry));
		const float kMoved = -9.0f;
		if (frames == 0 || frames->m_count == 0 || frames->m_pFrames[0].m_x == kMoved)
		{
			return;
		}
		for (unsigned int i = 1; i < frames->m_count; ++i)
		{
			frames->m_pFrames[i].m_x += across;
		}
		frames->m_pFrames[0].m_x = kMoved;
	}

	float NoticeSlide(unsigned int pixels)
	{
		const float width = static_cast<float>(pixels) * Head(Get(kScreen_Race)).m_noticeLetters * 2.0f / (1524.0f - 308.0f);
		const float share = width > 1.0f ? 1.0f : width;
		return (1.0f - share) * (308.0f - 150.0f) / (1524.0f - 150.0f) + share;
	}

	bool IsAtSide(unsigned int id)
	{
		if (FindEdge(id) != 0)
		{
			return true;
		}
		for (int screen = 0; screen < kScreenCount; ++screen)
		{
			const State& state = Get(screen);
			if (state.m_pLoadSet == 0)
			{
				continue;
			}
			const ScreenFile::Header& head = Head(state);
			for (unsigned int i = 0; i < head.m_rootCount; ++i)
			{
				if (head.m_pRoots[i].m_id == id)
				{
					return true;
				}
			}
		}
		return false;
	}

	void WritePlace(char* text, unsigned int size, unsigned int position)
	{
		const unsigned int kSuffixes[] = { HASH_POS_TH, HASH_POS_ST, HASH_POS_ND, HASH_POS_RD };
		const unsigned int name = kSuffixes[position <= 3 ? position : 0];
		const char* const suffix = EmSumoToolManager::ms_pSE_RTTI_SINGLETON->GetSceneManager()->GetTextString(kTextScene, name);
		sprintf_s(text, size, "%d%s", position, suffix != 0 ? suffix : "");
	}

	// A mod can bring texts in Japanese (guest/src/Mods.cpp), and this screen's letters are those of Europe's languages.
	bool HasEasternLetters(const char* text)
	{
		const unsigned char kFirst = 0xE3;  // what the three bytes of such a letter begin with, or more (UTF-8)
		for (; *text != 0; ++text)
		{
			if (static_cast<unsigned char>(*text) >= kFirst)
			{
				return true;
			}
		}
		return false;
	}

	// (the first text is the English one)
	const char* TapText(const char* text)
	{
		while (*text == '\xEF' || *text == '\x80')
		{
			++text;
		}
		const ScreenFile::Header& head = Head(Get(kScreen_Intro));
		for (unsigned int i = 0; i < head.m_textCount; ++i)
		{
			if (strcmp(head.m_pTexts[i].m_pWindows, text) == 0)
			{
				return head.m_pTexts[i].m_pMobile;
			}
		}
		return head.m_textCount != 0 && HasEasternLetters(text) ? head.m_pTexts[0].m_pMobile : text;
	}
}
