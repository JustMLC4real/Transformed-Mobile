// Not in the original (HUDTests.h).
#ifdef SASRT_MOBILE
#include "HUDTests.h"
#include "Libraries/SeSumoTool/SumoToolEm/ST_EmSumoToolManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneManager.h"
#include "Libraries/SeSumoTool/SumoTool/Hash.h"
#include "Libraries/Race/Source/RacingGame/HudMsgParam.h"
#include "Libraries/Race/Source/RacingGame/Message.h"
#include "Libraries/Race/Source/RacingGame/RaceHandler.h"
#include "Libraries/Race/Source/RacingGame/Race_GameTypeBase.h"
#include "GameInfo.h"
#include "GenHashTable_GameHashes.h"
#include "GenHashTable_ServiceHashes.h"
#include "GenHashTable_TextHashes.h"
#include "GenHashTable_HUDHashes.h"
#include "HUDManager.h"
#include "Inventory.h"
#include "Racer.h"
#include "ServiceList.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
	void GiveItems(float deltaTime)
	{
		static const char* const s_list = getenv("SART_GIVE");
		static const char* s_next = s_list;
		static float s_wait = 0.0f;
		if (s_list == 0 || (s_wait -= deltaTime) > 0.0f)
		{
			return;
		}
		s_wait = 3.0f;
		int weapon = 0;
		int shots = 0;
		if (sscanf(s_next, "%d,%d", &weapon, &shots) != 2)
		{
			return;
		}
		const char* const separator = strchr(s_next, ';');
		s_next = separator != 0 ? separator + 1 : s_list;
		for (int i = 0; i < RaceHandler::m_iNumCarsInRace; ++i)
		{
			Racer* const racer = RaceHandler::GetCar(i);
			Inventory* const inventory = racer != 0 ? static_cast<Inventory*>(racer->m_services.GetService(ServiceHash_INVENTORY)) : 0;
			if (inventory != 0)
			{
				inventory->RemoveWeapon(0);
				inventory->ClearEmptySlot();
				inventory->AddWeapon(weapon, shots, 0, 0, 0);
			}
		}
	}

	void PlayObject(const char* name)
	{
		SceneManager* const scenes = EmSumoToolManager::ms_pSE_RTTI_SINGLETON->GetSceneManager();
		scenes->PlayObjectAnimByHash(Hash(name), HUDHash_ANIM_ON_START, HUDHash_ANIM_OFF_END, PLAYBACK_LINEAR, true);
	}

	void ShowNotice(HUD::HUDManager* manager)
	{
		HUD::MsgParam params[2];
		params[0].m_string = "DRIFT LEVEL 2";
		params[1].m_float = 2.0f;
		manager->HandleMessage(HUD::HUD_MSG_SCORING_MOVE_QUEUE, 0, params, 2);
	}

	void ShowSecondLap(HUD::HUDManager*)
	{
		PlayObject("HUD_1PLAYER_P1\\LAPS");
	}

	void ShowFirstPlace(HUD::HUDManager* manager)
	{
		HUD::MsgParam place;
		place.m_int = 1;
		manager->HandleMessage(HUD::HUD_MSG_POSITION_SET, 0, &place, 1);
	}

	void ShowFinalLap(HUD::HUDManager*)
	{
		PlayObject("HUD_1PLAYER_P1\\LAP_FINAL");
	}

	void ShowFinished(HUD::HUDManager* manager)
	{
		HUD::MsgParam text;
		text.m_int = static_cast<int>(Hash("MODE_FINISHED"));
		manager->HandleMessage(HUD::HUD_MSG_ELIMINATED_SHOW, 0, 0, 0);
		manager->HandleMessage(HUD::HUD_MSG_ELIMINATED_SET_TEXT, 0, &text, 1);
	}

	// the panel of a time attack: a second lap, and the last
	void ShowTimeAttackLap(HUD::HUDManager* manager, int lap)
	{
		const HUD::MsgParam shown[3] = { HUD::MsgParam(lap == 1 ? 61.5f : 58.25f), HUD::MsgParam(60.0f), HUD::MsgParam(lap) };
		manager->HandleMessage(HUD::HUD_MSG_TIME_ATTACK_WT_SET_TEXT, 0, shown, 3);
	}

	struct Step
	{
		float m_time;  // seconds of racing
		void (*m_show)(HUD::HUDManager*);
	};
	const Step kSteps[] =
	{
		{ 2.0f, ShowNotice }, { 5.0f, ShowSecondLap }, { 7.0f, ShowFirstPlace }, { 10.0f, ShowFinalLap }, { 12.0f, ShowFinished },
	};

	void ShowMessages(HUD::HUDManager* manager, float deltaTime)
	{
		static const bool s_on = getenv("SART_HUDTEST") != 0;
		static float s_time = 0.0f;
		if (!s_on)
		{
			return;
		}
		const float before = s_time;
		s_time += deltaTime;
		if (RaceHandler::m_pCurrentGame->m_mode == HASH_HotLapWT)
		{
			for (int lap = 1; lap <= 2; ++lap)
			{
				if (before < lap * 5.0f && s_time >= lap * 5.0f)
				{
					ShowTimeAttackLap(manager, lap);
				}
			}
			return;
		}
		for (unsigned int i = 0; i < sizeof(kSteps) / sizeof(kSteps[0]); ++i)
		{
			if (before < kSteps[i].m_time && s_time >= kSteps[i].m_time)
			{
				kSteps[i].m_show(manager);
			}
		}
	}
}

void HUDTests::Update(HUD::HUDManager* manager, float deltaTime)
{
	if (RaceHandler::m_eRaceSituation == eRaceSituation_Racing)
	{
		GiveItems(deltaTime);
		ShowMessages(manager, deltaTime);
	}
}
#endif
