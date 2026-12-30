#include "MobileOptions.h"

#ifdef SASRT_MOBILE
#include "CSizedStringGen.h"
#include "ErrorHandlingManager.h"
#include "MobilePauseScenes.h"
#include "RaceNetworkManager.h"
#include "ToolSceneManager.h"
#include "User.h"
#include "Libraries/MemoryCard/Common/SeMemoryCardManager.h"
#include "Libraries/Race/Source/Frontend/cASNProfile.h"
#include "Libraries/Race/Source/Frontend/cFrontEndScene.h"
#include "Libraries/Race/Source/Frontend/cTouchMenuHelper.h"
#include "Libraries/Race/Source/RacingGame/GameAudioManager.h"
#include "Libraries/Race/Source/RacingGame/cFrontEndManager.h"
#include "Libraries/Race/Source/VehicleAudioTweaks.h"
#include "Libraries/SeSumoTool/SumoTool/Hash.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SiffScreenFit.h"
#include "SlAudio_Wwise/Common/SlAudio_Wwise.h"
#include "SlInput/Common/SlSingleTouchTracker.h"
#include <stdio.h>

using MobilePauseScenes::Play;
using MobilePauseScenes::PlaySound;

// The objects and key frames below are the iOS version's own, in its scenes. A number is the hash of a name that is not known.
namespace
{
	const unsigned int kTilesScene = Hash("IN_GAME_MENUBAR");
	const unsigned int kBarGroup = Hash("IN_GAME_MENUBAR\\MENU_BAR");
	// the button to go back; the Windows version has a BUTTON_BAR too, so the one in pause_ios.bin has other names
	const unsigned int kOwnName = 0x70580000;
	const unsigned int kBackScene = Hash("BUTTON_BAR") ^ kOwnName;
	const unsigned int kBackGroup = Hash("BUTTON_BAR\\BACK_BUTTON") ^ kOwnName;
	const unsigned int kBackPressGroup = Hash("BUTTON_BAR\\BACK_BUTTON_GROUP") ^ kOwnName;
	const unsigned int kBackArea = Hash("BUTTON_BAR\\BACK_POINTER") ^ kOwnName;

	const unsigned int kPressStart = Hash("PRESS_START");
	const unsigned int kPressEnd = Hash("PRESS_END");
	const unsigned int kAnimOnStart = Hash("ANIM_ON_START");
	const unsigned int kAnimOnEnd = Hash("ANIM_ON_END");
	const unsigned int kAnimOffStart = Hash("ANIM_OFF_START");
	const unsigned int kAnimOffEnd = Hash("ANIM_OFF_END");

	// The pages of the options.
	enum Page
	{
		Page_Audio,
		Page_Tilt,
		Page_Touch,
		Page_Settings, // of the way of steering in use
		Page_Count,
		Page_None = Page_Count
	};

	struct PageObjects
	{
		unsigned int m_scene;
		unsigned int m_group; // slides in from the right, off to the left
		unsigned int m_onStart;
		unsigned int m_onEnd;
		unsigned int m_button; // the button under the page's picture: the settings, back from them, the sound's reset
		unsigned int m_buttonGroup;
		unsigned int m_title; // the options outside the pause have a title on the page
		unsigned int m_allStar[2]; // the all star move's button and label: the port does it with the item button
	};

	const PageObjects kPages[Page_Count] = {
		{ Hash("AUDIO_OPTIONS"), Hash("AUDIO_OPTIONS\\CONTROLS_MENU"), Hash("ANIM_START"), Hash("ANIM_END"),
			0x3AD08FEB, 0x879EB774, Hash("AUDIO_OPTIONS\\TITLE_TEXT"), {} },
		{ Hash("CONTROLS_TILT"), Hash("CONTROLS_TILT\\MAINGROUP"), 0xC1E318E4, 0xA5815FB3,
			Hash("CONTROLS_TILT\\TOP_BUTTON"), Hash("CONTROLS_TILT\\TOP_BUTTON_GROUP"), Hash("CONTROLS_TILT\\TITLE_TEXT"),
			{ Hash("CONTROLS_TILT\\ALLSTAR"), 0x5BBB0B84 } },
		{ Hash("CONTROLS_OPTIONS"), Hash("CONTROLS_OPTIONS\\MAINGROUP"), 0x10144D3E, 0x3B96872F,
			Hash("CONTROLS_OPTIONS\\TOP_BUTTON"), Hash("CONTROLS_OPTIONS\\TOP_BUTTON_GROUP"), Hash("CONTROLS_OPTIONS\\TITLE_TEXT"),
			{ Hash("CONTROLS_OPTIONS\\ALLSTAR"), 0x30602BBB } },
		{ Hash("CONTROLS_MENU"), Hash("CONTROLS_MENU\\CONTROLS_MENU"), Hash("ANIM_START"), Hash("ANIM_END"),
			Hash("CONTROLS_MENU\\TOP_BUTTON"), Hash("CONTROLS_MENU\\TOP_BUTTON_GROUP"), Hash("CONTROLS_MENU\\TITLE_TEXT"), {} }
	};

	// The tiles under the pages: the sound, the way of steering in use, and outside the pause also the credits and all options'
	// defaults. (The original has both ways of steering, to choose from; here that is done in the app.)
	enum Tile
	{
		Tile_Audio = Page_Audio,
		Tile_Tilt = Page_Tilt,
		Tile_Touch = Page_Touch,
		Tile_Credits,
		Tile_Reset
	};
	const int kTilesInPause = 2;
	const int kTilesOutside = 4;

	struct TileLook
	{
		const char* m_icon;
		const char* m_text;
		unsigned int m_textScene; // one of the file that has the text
	};

	const TileLook kTiles[] = {
		{ "MenuIcon_Audio.tga", "PAUSE_AUDIO", kTilesScene },
		{ "MenuIcon_Tilt.tga", "PAUSE_TILT", kTilesScene },
		{ "MenuIcon_Touch.tga", "PAUSE_TOUCH", kTilesScene },
		{ "MenuIcon_Credits.tga", "CREDITSFE", Hash("MENUSCENE") }, // (the Windows version's main menu)
		{ "MenuIcon_Reset.tga", "RESET", kBackScene }
	};
	const unsigned int kIconScene = kBackScene; // its file has all of the icons
	const int kSceneTiles = 8; // a tile's place is its group's in every key frame
	const float kTileMiddle = 512.0f;
	const float kTileWidth = 204.8f;
	const float kTileY = 595.0f;
	const unsigned int kTileSelected = 0x121342B7;
	const unsigned int kTileUnselected = 0x728350FD;

	// The sound page's rows: a bar with a handle.
	struct VolumeRow
	{
		unsigned int m_area; // the row's background
		const char* m_slider; // of the sound engine
		int m_testSound;
		unsigned int cASNProfile::*m_saved;
	};

	enum
	{
		Volume_Effects,
		Volume_Count = 4
	};
	const VolumeRow kVolumes[Volume_Count] = {
		{ 0x8B6ED4E9, "Slider_SFX", GameAudioManager::kVolumeTest_Effects, &cASNProfile::m_sFXVolume },
		{ 0xA82F9926, "Slider_Music", GameAudioManager::kVolumeTest_Music, &cASNProfile::m_musicVolume },
		{ 0xDAABA60F, "Slider_Announcer", GameAudioManager::kVolumeTest_Voice, &cASNProfile::m_announcerVolume },
		{ 0xDAC37FDB, "Slider_Audience", GameAudioManager::kVolumeTest_Crowd, &cASNProfile::m_audienceVolume }
	};
	const unsigned int kVolumeDefault = 75;
	const unsigned int kHandleFirst = 0x84968910; // the key frames of the handle at 0 and at 100
	const unsigned int kHandleLast = 0x4797C3B9;
	const unsigned int kBarFirst = 0x7B732764; // and of the bar
	const unsigned int kBarLast = 0x05D03F47;
	const float kHandleX = 513.5f; // the handle's middle at 0, and how far it goes
	const float kHandleWay = 389.5f;

	// The settings' rows with YES and NO.
	struct ToggleRow
	{
		unsigned int m_group;
		unsigned int m_yes;
		unsigned int m_no;
	};

	enum Toggle
	{
		Toggle_InvertFlight,
		Toggle_InvertStunts,
		Toggle_FlightAssist,
		Toggle_Count
	};

	const ToggleRow kToggles[Toggle_Count] = {
		{ 0x0C3467EF, 0xB1F4880D, 0xCAB493A1 },
		{ 0xEBDD0A3D, 0xD11A2E86, 0x29C0EB84 },
		{ 0x5E7B55AD, 0x43DDFCC5, 0x75191473 }
	};
	const unsigned int kToggleNo = 0x91A08944; // the key frames with NO and with YES in red
	const unsigned int kToggleYes = 0xBB9AFC3D;

	// and the help with steering: one of three choices between two arrows
	const int kAssistLast = 2;
	const char* const kAssistTexts[kAssistLast + 1] = { "OFF", "LOW", "HIGH" };
	const unsigned int kNextStart = 0xB2CFFEEE; // the key frames of a text making room for the next one, and for the one before
	const unsigned int kNextEnd = 0x87C12992;
	const unsigned int kPreviousStart = 0x768CB0BE;
	const unsigned int kPreviousEnd = 0x3194ED3B;

	// What a touch area is for: these and the number of the tile or row.
	enum Area
	{
		Area_Back = 0x10,
		Area_PageButton = 0x20,
		Area_Tile = 0x30,
		Area_Volume = 0x40,
		Area_Yes = 0x50,
		Area_No = 0x60,
		Area_Previous = 0x70,
		Area_Next = 0x80,
		Area_KindMask = 0xF0
	};

	enum State
	{
		State_Closed,
		State_Open,
		State_ResetQuestion,
		State_Leaving
	};

	unsigned int NumberedObject(const char* format, int number)
	{
		char name[64];
		sprintf_s(name, sizeof(name), format, number);
		return Hash(name);
	}

	class Options : public ITouchMenu
	{
	public:
		Options() : m_state(State_Closed), m_pUser(0), m_inPause(true), m_page(Page_None), m_exit(MobileOptions::Exit_None), m_heldVolume(-1)
		{
			for (int row = 0; row < Volume_Count; ++row)
			{
				m_volumes[row] = 0;
				m_volumeTexts[row] = 0;
			}
		}

		void Open(User* user, unsigned int renderList, bool inPause);
		MobileOptions::Exit Update(bool back);
		void Close();

		virtual void TouchMenu_AreaPressed(unsigned int area) override;
		virtual void TouchMenu_AreaReleased(unsigned int area) override;
		virtual void TouchMenu_AreaReleasedOutside(unsigned int area) override;

		State m_state;

	private:
		// the page of the way of steering in use
		Page GetControlPage() const
		{
			return m_pUser->m_controlOptions.IsTiltChosen() ? Page_Tilt : Page_Touch;
		}

		int GetTileCount() const
		{
			return m_inPause ? kTilesInPause : kTilesOutside;
		}

		Tile GetTile(int place) const
		{
			const Tile tiles[kTilesOutside] = { Tile_Audio, static_cast<Tile>(GetControlPage()), Tile_Credits, Tile_Reset };
			return tiles[place];
		}

		void Leave(MobileOptions::Exit exit);
		void ShowPage(Page page, bool back);
		void ShowTiles();
		void TileReleased(Tile tile);
		void PageButtonReleased();
		void BackReleased();
		bool IsSliding() const;

		// all options' defaults
		void AskReset();
		static void ResetAnswered(void* options, int answer);

		// the sound page
		void LoadVolumes();
		void ShowVolume(int row);
		void ChangeVolume(int row, unsigned int volume);
		void DragVolume();
		void SaveVolumes();
		void Save();

		// the settings page
		void ShowSettings();
		bool GetToggle(Toggle toggle) const;
		void SetToggle(Toggle toggle, bool on);
		void StepAssist(int step);
		void ShowAssistText(int text, int value);

		void UseTouch();

		User* m_pUser;
		bool m_inPause;
		Page m_page;
		MobileOptions::Exit m_exit;
		int m_heldVolume; // the row whose handle is held, or -1
		unsigned int m_volumes[Volume_Count];
		CSizedStringGen* m_volumeTexts[Volume_Count];
	};

	Options s_options;

	void Options::Open(User* user, unsigned int renderList, bool inPause)
	{
		m_pUser = user;
		m_inPause = inPause;
		MobilePauseScenes::Create(kTilesScene, renderList);
		MobilePauseScenes::Create(kBackScene, renderList);
		for (const PageObjects& page : kPages)
		{
			MobilePauseScenes::Create(page.m_scene, renderList);
			if (inPause)
			{
				ToolSceneManager()->HideObject(page.m_title, true);
			}
			ToolSceneManager()->HideObject(page.m_allStar[0], true);
			ToolSceneManager()->HideObject(page.m_allStar[1], true);
		}
		ToolSceneManager()->HideObject(0xA4A68C59, true); // the settings' "SELECT" button, for a game pad

		LoadVolumes();
		Play(kBarGroup, kAnimOnStart, kAnimOnEnd, true);
		Play(kBackGroup, Hash("OFF"), Hash("ON"), false);
		m_state = State_Open;
		m_page = Page_None;
		ShowPage(GetControlPage(), false);
	}

	void Options::Leave(MobileOptions::Exit exit)
	{
		Save();
		PlaySound(cFrontEndScene::kSound_LargePaneOff);
		Play(kPages[m_page].m_group, kAnimOffStart, kAnimOffEnd, false);
		Play(kBackGroup, kAnimOffStart, kAnimOffEnd, false);
		Play(kBarGroup, kAnimOnEnd, kAnimOnStart, true);
		for (int tile = 0; tile < GetTileCount(); ++tile)
		{
			ToolSceneManager()->HideObject(NumberedObject("IN_GAME_MENUBAR\\GROUP_%d", tile), true);
		}
		m_exit = exit;
		m_state = State_Leaving;
	}

	// The page in use slides off and another one in; back (from the settings) the other way.
	void Options::ShowPage(Page page, bool back)
	{
		if (m_page != Page_None)
		{
			Play(kPages[m_page].m_group, back ? Hash("BACK_START") : kAnimOffStart, back ? Hash("BACK_END") : kAnimOffEnd, false);
		}
		if (page == Page_Settings)
		{
			ShowSettings();
		}
		const PageObjects& objects = kPages[page];
		Play(objects.m_buttonGroup, kPressStart, kPressStart, true);
		Play(objects.m_group, back ? kAnimOffEnd : objects.m_onStart, back ? kAnimOffStart : objects.m_onEnd, false);
		PlaySound(cFrontEndScene::kSound_SmallPaneOn);
		m_page = page;
		ShowTiles();
		UseTouch();
	}

	void Options::ShowTiles()
	{
		const Page selected = m_page == Page_Settings ? GetControlPage() : m_page;
		for (int place = 0; place < kSceneTiles; ++place)
		{
			const unsigned int group = NumberedObject("IN_GAME_MENUBAR\\GROUP_%d", place);
			if (place >= GetTileCount())
			{
				ToolSceneManager()->HideObject(group, true);
				continue;
			}
			const Tile tile = GetTile(place);
			MobilePauseScenes::Place(group, kTileMiddle + (place - (GetTileCount() - 1) * 0.5f) * kTileWidth, kTileY);
			const unsigned int look = static_cast<int>(tile) == selected ? kTileSelected : kTileUnselected;
			Play(group, look, look, true);
			ToolSceneManager()->SetNewTexture(NumberedObject("IN_GAME_MENUBAR\\FULL_SIZE_TEXTURE_%d", place), Hash(kTiles[tile].m_icon), kIconScene);
			ToolSceneManager()->ChangeTextObjectString(NumberedObject("IN_GAME_MENUBAR\\TEXT_%d", place), Hash(kTiles[tile].m_text), kTiles[tile].m_textScene);
			ToolSceneManager()->HideObject(NumberedObject("IN_GAME_MENUBAR\\DIFF_COMPLETE_%d", place), true);
			ToolSceneManager()->HideObject(NumberedObject("IN_GAME_MENUBAR\\SELECTED_ICON_%d", place), true); // (the way in use)
		}
	}

	void Options::TileReleased(Tile tile)
	{
		if (tile == Tile_Credits)
		{
			PlaySound(cFrontEndScene::kSound_Select);
			Leave(MobileOptions::Exit_Credits);
			return;
		}
		if (tile == Tile_Reset)
		{
			PlaySound(cFrontEndScene::kSound_Select);
			AskReset();
			return;
		}
		const Page page = static_cast<Page>(tile);
		if (page == m_page)
		{
			return;
		}
		PlaySound(cFrontEndScene::kSound_Navigate);
		ShowPage(page, false);
	}

	void Options::AskReset()
	{
		PopUpManager::ms_pSE_RTTI_SINGLETON->PostOpenRequest(Hash("kRESETDEFAULTS"), ResetAnswered, this, -1, 0, 0, -1, 0);
		m_state = State_ResetQuestion;
	}

	void Options::ResetAnswered(void* options, int answer)
	{
		Options* const self = static_cast<Options*>(options);
		if (self->m_state != State_ResetQuestion)
		{
			return;
		}
		self->m_state = State_Open;
		if (answer != 0)
		{
			g_ASNProfile->InitialiseOptions();
			// (the original forgot this one; the profile's name for it is a wrong guess)
			self->m_pUser->m_controlOptions.m_pilotAid = g_ASNProfile->m_lastPlayers;
			self->LoadVolumes();
			self->Save();
			self->ShowPage(self->GetControlPage(), false);
		}
		self->UseTouch();
	}

	void Options::PageButtonReleased()
	{
		PlaySound(cFrontEndScene::kSound_Select);
		if (m_page == Page_Audio)
		{
			Play(kPages[Page_Audio].m_buttonGroup, kPressEnd, kPressStart, true);
			for (int row = 0; row < Volume_Count; ++row)
			{
				ChangeVolume(row, kVolumeDefault);
			}
		}
		else if (m_page == Page_Settings)
		{
			BackReleased();
		}
		else
		{
			ShowPage(Page_Settings, false);
		}
	}

	// From the settings back to their page; from the other pages to where the options were opened.
	void Options::BackReleased()
	{
		if (m_page != Page_Settings)
		{
			Leave(MobileOptions::Exit_Back);
			return;
		}
		ShowPage(GetControlPage(), true);
	}

	bool Options::IsSliding() const
	{
		SceneManager* const scenes = ToolSceneManager();
		for (const PageObjects& page : kPages)
		{
			if (!scenes->IsObjectAnimFinished(page.m_group))
			{
				return true;
			}
		}
		return !scenes->IsObjectAnimFinished(kBackGroup) || !scenes->IsObjectAnimFinished(kBarGroup);
	}

	void Options::LoadVolumes()
	{
		for (int row = 0; row < Volume_Count; ++row)
		{
			m_volumes[row] = g_ASNProfile != 0 ? g_ASNProfile->*kVolumes[row].m_saved : kVolumeDefault;
			if (m_volumeTexts[row] == 0)
			{
				m_volumeTexts[row] = new CSizedStringGen(8);
			}
			ToolSceneManager()->ChangeTextObjectString(NumberedObject("AUDIO_OPTIONS\\PERCENTSHUT_0%d", row + 1), m_volumeTexts[row]);
			ShowVolume(row);
		}
	}

	void Options::ShowVolume(int row)
	{
		const unsigned int volume = m_volumes[row];
		const float share = static_cast<float>(volume) / 100.0f;
		SceneManager* const scenes = ToolSceneManager();
		scenes->SetObjectKeyframeByHash(NumberedObject("AUDIO_OPTIONS\\SHUTTLE_0%d", row + 1), kHandleFirst, kHandleLast, share, false);
		scenes->SetObjectKeyframeByHash(NumberedObject("AUDIO_OPTIONS\\PERCENT_0%d", row + 1), kBarFirst, kBarLast, share, true);
		sprintf_s(m_volumeTexts[row]->m_pBuffer, m_volumeTexts[row]->m_uSize, "%u", volume);
	}

	void Options::ChangeVolume(int row, unsigned int volume)
	{
		if (m_volumes[row] == volume)
		{
			return;
		}
		const VolumeRow& sound = kVolumes[row];
		GameAudioManager::PlayVolumeTestSound(sound.m_testSound, volume > m_volumes[row]);
		m_volumes[row] = volume;
		SlAudio_Wwise::SetRTPCValue(SlAudio_Wwise::GetIDFromString(sound.m_slider), static_cast<float>(volume), 0xFFFFFFFF);
		if (row == Volume_Effects)
		{
			SetSoundEffectsVolume(static_cast<float>(volume) / 100.0f);
		}
		ShowVolume(row);
	}

	// the held handle follows the finger
	void Options::DragVolume()
	{
		const SlSingleTouchTracker* const finger = cFrontEndManager::ms_pSE_RTTI_SINGLETON->m_pTouchHelperPtr->m_pTracker;
		float x = static_cast<float>(finger->m_x) / 1000.0f;
		float y = static_cast<float>(finger->m_y) / 1000.0f;
		SiffScreenFit::PointFromScreen(&x, &y);
		const float share = (MobilePauseScenes::FromAreaX(x) - kHandleX) / kHandleWay;
		const float inside = share < 0.0f ? 0.0f : (share > 1.0f ? 1.0f : share);
		ChangeVolume(m_heldVolume, static_cast<unsigned int>(inside * 100.0f + 0.5f));
	}

	void Options::SaveVolumes()
	{
		if (g_ASNProfile == 0)
		{
			return;
		}
		for (int row = 0; row < Volume_Count; ++row)
		{
			g_ASNProfile->*kVolumes[row].m_saved = m_volumes[row];
		}
	}

	// (the profile takes the ways of steering and their settings from the user itself)
	void Options::Save()
	{
		SaveVolumes();
		if (g_ASNProfile != 0)
		{
			g_ASNProfile->OnSave();
			SeMemoryCardManager::ms_pSE_RTTI_SINGLETON->StartAutoSave();
		}
	}

	void Options::ShowSettings()
	{
		const bool tilt = GetControlPage() == Page_Tilt;
		SceneManager* const scenes = ToolSceneManager();
		// (the fifth is the buttons' height when tilting, which the player changes in the app here)
		scenes->SetToKeyframe(Hash("CONTROLS_MENU\\OPTION_BARS"), Hash("4_OPTIONS"), true);
		scenes->SetNewTexture(Hash("CONTROLS_MENU\\INFO_ICON"), Hash(kTiles[tilt ? Tile_Tilt : Tile_Touch].m_icon));
		for (int toggle = 0; toggle < Toggle_Count; ++toggle)
		{
			scenes->SetToKeyframe(kToggles[toggle].m_group, GetToggle(static_cast<Toggle>(toggle)) ? kToggleYes : kToggleNo, true);
		}
		ShowAssistText(1, static_cast<int>(m_pUser->m_controlOptions.m_pilotAid));
	}

	// The rows' meaning is the iOS version's. (m_invertFlight 0 is YES, there and in the Windows version; m_invertStunts 0 is
	// NO, where the Windows version said ON for the same stunts.)
	bool Options::GetToggle(Toggle toggle) const
	{
		const UserControlOptions& options = m_pUser->m_controlOptions;
		switch (toggle)
		{
		case Toggle_InvertFlight:
			return options.m_invertFlight == 0;
		case Toggle_InvertStunts:
			return options.m_invertStunts != 0;
		default:
			return options.m_flightAssist != 0;
		}
	}

	void Options::SetToggle(Toggle toggle, bool on)
	{
		if (GetToggle(toggle) == on)
		{
			return;
		}
		UserControlOptions& options = m_pUser->m_controlOptions;
		switch (toggle)
		{
		case Toggle_InvertFlight:
			options.m_invertFlight = !on;
			break;
		case Toggle_InvertStunts:
			options.m_invertStunts = on;
			break;
		default:
			options.m_flightAssist = on;
			break;
		}
		PlaySound(cFrontEndScene::kSound_Navigate);
		Play(kToggles[toggle].m_group, on ? kToggleNo : kToggleYes, on ? kToggleYes : kToggleNo, true);
	}

	// The row has two texts: the shown one goes to the side and fades, the new one comes from the other side.
	void Options::StepAssist(int step)
	{
		const int shown = static_cast<int>(m_pUser->m_controlOptions.m_pilotAid);
		const int wanted = shown + step;
		if (wanted < 0 || wanted > kAssistLast)
		{
			return;
		}
		m_pUser->m_controlOptions.m_pilotAid = wanted;
		PlaySound(cFrontEndScene::kSound_Navigate);
		ShowAssistText(1, shown);
		ShowAssistText(2, wanted);
		Play(Hash("CONTROLS_MENU\\TOGGLE_TEXT_GROUP_1"), step > 0 ? kNextStart : kPreviousStart, step > 0 ? kNextEnd : kPreviousEnd, true);
	}

	void Options::ShowAssistText(int text, int value)
	{
		ToolSceneManager()->ChangeTextObjectString(NumberedObject("CONTROLS_MENU\\TEXT_TOGGLE_%d_1", text), Hash(kAssistTexts[value]));
	}

	void Options::UseTouch()
	{
		MobilePauseScenes::ClearAreas();
		MobilePauseScenes::AddArea(kBackArea, Area_Back);
		MobilePauseScenes::AddArea(kPages[m_page].m_button, Area_PageButton);
		for (int tile = 0; tile < GetTileCount(); ++tile)
		{
			MobilePauseScenes::AddArea(NumberedObject("IN_GAME_MENUBAR\\TILE_%d", tile), Area_Tile + tile);
		}
		if (m_page == Page_Audio)
		{
			for (int row = 0; row < Volume_Count; ++row)
			{
				MobilePauseScenes::AddArea(kVolumes[row].m_area, Area_Volume + row);
			}
		}
		else if (m_page == Page_Settings)
		{
			for (int toggle = 0; toggle < Toggle_Count; ++toggle)
			{
				MobilePauseScenes::AddArea(kToggles[toggle].m_yes, Area_Yes + toggle);
				MobilePauseScenes::AddArea(kToggles[toggle].m_no, Area_No + toggle);
			}
			MobilePauseScenes::AddArea(Hash("CONTROLS_MENU\\BUTTON_LEFT_POINTERAREA_1"), Area_Previous);
			MobilePauseScenes::AddArea(Hash("CONTROLS_MENU\\BUTTON_RIGHT_POINTERAREA_1"), Area_Next);
		}
		MobilePauseScenes::StartTouch(this);
	}

	void Options::TouchMenu_AreaPressed(unsigned int area)
	{
		if (m_state != State_Open || IsSliding())
		{
			return;
		}
		const int number = area & ~Area_KindMask;
		switch (area & Area_KindMask)
		{
		case Area_Back:
			PlaySound(cFrontEndScene::kSound_Select);
			Play(kBackPressGroup, kPressStart, kPressEnd, true);
			break;
		case Area_PageButton:
			Play(kPages[m_page].m_buttonGroup, kPressStart, kPressEnd, true);
			break;
		case Area_Volume:
			Play(NumberedObject("AUDIO_OPTIONS\\SHUTTLE_BUTTON_GROUP_%d", number + 1), kPressStart, kPressEnd, true);
			m_heldVolume = number;
			break;
		case Area_Previous:
			Play(Hash("CONTROLS_MENU\\LEFT_TOGGLE_BUTTON_1"), kPressStart, kPressEnd, true);
			break;
		case Area_Next:
			Play(Hash("CONTROLS_MENU\\RIGHT_TOGGLE_BUTTON_1"), kPressStart, kPressEnd, true);
			break;
		}
	}

	// the end of a press, on the area or beside it: the button's own colour again
	void Options::TouchMenu_AreaReleasedOutside(unsigned int area)
	{
		if (m_state != State_Open)
		{
			return;
		}
		const int number = area & ~Area_KindMask;
		switch (area & Area_KindMask)
		{
		case Area_PageButton:
			Play(kPages[m_page].m_buttonGroup, kPressEnd, kPressStart, true);
			break;
		case Area_Volume:
			if (m_heldVolume == number)
			{
				Play(NumberedObject("AUDIO_OPTIONS\\SHUTTLE_BUTTON_GROUP_%d", number + 1), kPressEnd, kPressStart, true);
				m_heldVolume = -1;
			}
			break;
		case Area_Previous:
			Play(Hash("CONTROLS_MENU\\LEFT_TOGGLE_BUTTON_1"), kPressEnd, kPressStart, true);
			break;
		case Area_Next:
			Play(Hash("CONTROLS_MENU\\RIGHT_TOGGLE_BUTTON_1"), kPressEnd, kPressStart, true);
			break;
		}
	}

	void Options::TouchMenu_AreaReleased(unsigned int area)
	{
		const int number = area & ~Area_KindMask;
		const unsigned int kind = area & Area_KindMask;
		if (m_state != State_Open)
		{
			return;
		}
		if (IsSliding() && kind != Area_Volume)
		{
			return;
		}
		switch (kind)
		{
		case Area_Back:
			BackReleased();
			break;
		case Area_PageButton:
			PageButtonReleased();
			break;
		case Area_Tile:
			TileReleased(GetTile(number));
			break;
		case Area_Yes:
			SetToggle(static_cast<Toggle>(number), true);
			break;
		case Area_No:
			SetToggle(static_cast<Toggle>(number), false);
			break;
		case Area_Previous:
			StepAssist(-1);
			TouchMenu_AreaReleasedOutside(area);
			break;
		case Area_Next:
			StepAssist(1);
			TouchMenu_AreaReleasedOutside(area);
			break;
		default:
			TouchMenu_AreaReleasedOutside(area);
			break;
		}
	}

	MobileOptions::Exit Options::Update(bool back)
	{
		switch (m_state)
		{
		case State_Open:
			cFrontEndManager::ms_pSE_RTTI_SINGLETON->m_pTouchHelperPtr->Update(false);
			if (m_heldVolume >= 0)
			{
				DragVolume();
			}
			if (back && m_state == State_Open && !IsSliding())
			{
				PlaySound(cFrontEndScene::kSound_Select);
				BackReleased();
			}
			break;
		case State_Leaving:
			if (!IsSliding())
			{
				return m_exit;
			}
			break;
		default:
			break;
		}
		return MobileOptions::Exit_None;
	}

	void Options::Close()
	{
		if (m_state == State_Closed)
		{
			return;
		}
		if (m_state != State_Leaving)
		{
			SaveVolumes();
		}
		m_state = State_Closed;
		m_heldVolume = -1;
		MobilePauseScenes::StopTouch(this);
		MobilePauseScenes::Kill(kTilesScene);
		MobilePauseScenes::Kill(kBackScene);
		for (const PageObjects& page : kPages)
		{
			MobilePauseScenes::Kill(page.m_scene);
		}
	}
}

namespace MobileOptions
{
	void Open(User* user, unsigned int renderList, bool inPause)
	{
		s_options.Open(user, renderList, inPause);
	}

	Exit Update(bool back)
	{
		return s_options.Update(back);
	}

	bool IsLeaving()
	{
		return s_options.m_state == State_Leaving;
	}

	void Close()
	{
		s_options.Close();
	}
}
#endif
