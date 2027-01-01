// The world tour time attack HUD. Update counts the message timer down, then plays the
// message's out animation (and hides the extra object when the timer was already 0).
// SetIcons sets the textures of the medal and the target icons, hides three pieces, and
// stores the target icon.
#include "CSizedStringGen.inl"
#include "ToolSceneManager.h"
#include "CSizedStringGen.h"
#include "CurrentKeyFrameState.h"
#include "Libraries/SeSumoTool/SumoToolEm/ST_EmSumoToolManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneManager.h"
#include "HUDObject_GMTimeAttack.h"
#include "HUDObject_GMTimeAttackWT.h"
#include "HUDObjectNames.h"
#include "SlCore/Common/SlColour.h"
#include "GenHashTable_TextHashes.h"
#include "GenHashTable_HUDHashes.h"
#include "SlCore/Common/SlColourStatic.h"
#include "Libraries/SeSumoTool/SumoTool/Hash.h"
#include <math.h>
#ifdef SASRT_MOBILE
#include "Libraries/SeSumoTool/SumoTool/Siff/HudOverlay.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/HudRequests.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SiffScreenFit.h"
#endif
#include <stdio.h>

namespace HUD
{
	namespace
	{
		const unsigned int kTexture_Blank = DESC_Ring_Dot_Small;
	}

	namespace
	{
		const unsigned int kWT_TextSize = 32;
	}

	HUDObject_GMTimeAttackWT::HUDObject_GMTimeAttackWT(unsigned int index)
		: HUDObject("GMTimeAttackWT", index, HUD::HUD_OBJ_TIME_ATTACK_WT,
			static_cast<GenHashTable_HUDHashes>(HUDHash_ANIM_ON_START), static_cast<GenHashTable_HUDHashes>(HUDHash_ANIM_ON_END),
			HUDHash_ANIM_OFF_START, HUDHash_ANIM_OFF_END)
	{
		m_text0 = new CSizedStringGen(kWT_TextSize);
		m_time = new CSizedStringGen(kWT_TextSize);
		m_target = new CSizedStringGen(kWT_TextSize);
		m_delta = new CSizedStringGen(kWT_TextSize);
		m_text4 = new CSizedStringGen(kWT_TextSize);
		m_messageTimer = 0.0f;
#ifdef SASRT_MOBILE
		m_medals = 0;
#endif
		InternalReset();
	}

	HUDObject_GMTimeAttackWT::~HUDObject_GMTimeAttackWT()
	{
		delete m_text0;
		delete m_time;
		delete m_target;
		delete m_delta;
		delete m_text4;
	}

#ifdef SASRT_MOBILE
	// Not in the original: the iOS version's panel, whose bars for the laps are its lights, all green, yellow in the
	// second lap and red in the last (here the character's head stands for each lap)
	static bool TimeAttack_HasLights(unsigned int view)
	{
		return HudOverlay::Has(g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_WT].m_hashes[view]);
	}

	void HUDObject_GMTimeAttackWT::SetLightColour(unsigned int colour)
	{
		for (unsigned int i = 0; i < 3; ++i)
		{
			HUD_SetObjectColour(m_viewColumn, HUD::HUD_OBJ_TIME_ATTACK_WT_HEAD_1 + i, SlColour<0, 1, 2, 3>(colour));
		}
	}

	void HUDObject_GMTimeAttackWT::Show(unsigned int flag)
	{
		HUDObject::Show(flag);
		if (m_on != 0 && TimeAttack_HasLights(m_viewColumn))
		{
			UseLights();
		}
	}

	void HUDObject_GMTimeAttackWT::ScreenChanged()
	{
		if (m_on == 0)
		{
			return;
		}
		if (TimeAttack_HasLights(m_viewColumn))
		{
			UseLights();
			const unsigned int kColours[] = { 0xFF00FF00, 0xFF00FFFF, 0xFF0000FF };
			SetLightColour(kColours[m_medals]);
			return;
		}
		for (unsigned int i = 0; i < 3; ++i)
		{
			const unsigned int head = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_WT_HEAD_1 + i].m_hashes[m_viewColumn];
			ToolSceneManager()->SetOverrideType(head, OverrideType_None);
			ToolSceneManager()->SetNewTexture(head, i <= m_medals ? m_targetIcon : kTexture_Blank);
		}
	}

	void HUDObject_GMTimeAttackWT::UseLights()
	{
		const HudRequests::Unnoted unnoted;
		SceneManager* const scenes = ToolSceneManager();
		for (unsigned int i = 0; i < 3; ++i)
		{
			scenes->HideObject(g_HUDObjectNames[HUD::HUD_OBJ_STRIKE_1 + i].m_hashes[m_viewColumn], true);
		}
		const unsigned int total = g_HUDObjectNames[HUD::HUD_OBJ_TIME_CENTRAL_TOTAL_WT].m_hashes[m_viewColumn];
		scenes->PlayObjectAnimByHash(total, HUDHash_ANIM_ON_END, HUDHash_ANIM_ON_END, PLAYBACK_LINEAR, true);
		scenes->PlayObjectAnimByHash(g_HUDObjectNames[HUD::HUD_OBJ_POP_OUT].m_hashes[m_viewColumn], HUDHash_ANIM_ON_START, HUDHash_ANIM_ON_START, PLAYBACK_LINEAR, true);
		// the panel keeps to the edge of a wider screen, but the difference and the message to the middle
		const float toMiddle = -SiffScreenFit::First(SiffScreenFit::Current().m_x);
		HudOverlay::MoveTextFrames(g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_MESSAGE_TEXT_WT].m_hashes[m_viewColumn], toMiddle);
		const unsigned int delta = g_HUDObjectNames[HUD::HUD_OBJ_TIME_CENTRAL_LAP_WT].m_hashes[m_viewColumn];
		const CurrentKeyFrameState* const state = scenes->GetObjectState(delta);
		if (state != 0 && (scenes->GetOverrideType(delta) & OverrideType_Position) == 0)
		{
			SetPosition(HUD::HUD_OBJ_TIME_CENTRAL_LAP_WT, state->m_x + toMiddle, state->m_y);
		}
	}
#endif

	// the race time and the target time; the target is shown in red, or in the viewport colour once
	// the time has gone past it
	void HUDObject_GMTimeAttackWT::SetTimes(float, float time, float, float target)
	{
		unsigned int minutes;
		unsigned int seconds;
		unsigned int milliseconds;
		TimeToMinSecMillis(time, &minutes, &seconds, &milliseconds);
		sprintf_s(m_time->m_pBuffer, m_time->m_uSize, "%02u:%02u:%03u", minutes, seconds, milliseconds);
		const unsigned int timeObject = g_HUDObjectNames[HUD::HUD_OBJ_GHOST_TIME_WT].m_hashes[m_viewColumn];
		CSizedStringGen* const timeText = m_time;
		ToolSceneManager()->ChangeTextObjectString(timeObject, timeText);
		TimeToMinSecMillis(target, &minutes, &seconds, &milliseconds);
		sprintf_s(m_target->m_pBuffer, m_target->m_uSize, "%02u:%02u:%03u", minutes, seconds, milliseconds);
		const unsigned int targetObject = g_HUDObjectNames[HUD::HUD_OBJ_TIME_CENTRAL_TOTAL_WT].m_hashes[m_viewColumn];
		CSizedStringGen* const targetText = m_target;
		ToolSceneManager()->ChangeTextObjectString(targetObject, targetText);
		unsigned int colour = SlColourStatic<SlColourRGBA>::RED.m_packed;
		if (target < time)
		{
			colour = GetViewportColour().m_packed;
		}
		HUD_SetObjectColour(m_viewColumn, HUD::HUD_OBJ_TIME_CENTRAL_TOTAL_WT, SlColour<0, 1, 2, 3>(colour));
	}

	// the difference to the target (plus in red, minus in green) and the medal message: 1 and 2 show
	// the message for the first or second medal with its icon, -1 shows no message
	void HUDObject_GMTimeAttackWT::SetText(float time, float best, int medal)
	{
		if (best > 0.0f)
		{
			const unsigned int popOut = g_HUDObjectNames[HUD::HUD_OBJ_POP_OUT].m_hashes[m_viewColumn];
			SceneManager* const showScenes = ToolSceneManager();
			showScenes->ShowObject(popOut, true);
			const unsigned int popOutAnim = g_HUDObjectNames[HUD::HUD_OBJ_POP_OUT].m_hashes[m_viewColumn];
			SceneManager* const playScenes = ToolSceneManager();
			playScenes->PlayObjectAnimByHash(popOutAnim, HUDHash_ANIM_ON_START, HUDHash_ANIM_ON_END, PLAYBACK_LINEAR, true);
			char sign = '+';
			unsigned int colour = SlColourStatic<SlColourRGBA>::RED.m_packed;
			const float delta = fabsf(time - best);
			if (time < best)
			{
				sign = '-';
				colour = SlColourStatic<SlColourRGBA>::GREEN.m_packed;
			}
			unsigned int minutes;
			unsigned int seconds;
			unsigned int milliseconds;
			TimeToMinSecMillis(delta, &minutes, &seconds, &milliseconds);
			sprintf_s(m_delta->m_pBuffer, m_delta->m_uSize, "%c%02u:%02u:%03u", static_cast<int>(sign), minutes, seconds, milliseconds);
			const unsigned int deltaObject = g_HUDObjectNames[HUD::HUD_OBJ_TIME_CENTRAL_LAP_WT].m_hashes[m_viewColumn];
			CSizedStringGen* const deltaText = m_delta;
			ToolSceneManager()->ChangeTextObjectString(deltaObject, deltaText);
			HUD_SetObjectColour(m_viewColumn, HUD::HUD_OBJ_TIME_CENTRAL_LAP_WT, SlColour<0, 1, 2, 3>(colour));
		}
#ifdef SASRT_MOBILE
		if (medal == 1 || medal == 2)
		{
			m_medals = static_cast<unsigned int>(medal);
		}
#endif
		if (medal == 1)
		{
			const unsigned int timeAttackMessageTextWt = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_MESSAGE_TEXT_WT].m_hashes[m_viewColumn];
			SceneManager* const textScenes = ToolSceneManager();
			textScenes->ChangeTextObjectString(timeAttackMessageTextWt, HASH_LAP_2);
#ifdef SASRT_MOBILE
			if (TimeAttack_HasLights(m_viewColumn))
			{
				SetLightColour(0xFF00FFFF);
			}
#endif
			const unsigned int strike1 = g_HUDObjectNames[HUD::HUD_OBJ_STRIKE_1].m_hashes[m_viewColumn];
			SceneManager* const showScenes = ToolSceneManager();
			showScenes->ShowObject(strike1, true);
			const unsigned int icon = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_WT_HEAD_2].m_hashes[m_viewColumn];
			const unsigned int texture = m_targetIcon;
			SceneManager* const textureScenes = ToolSceneManager();
#ifdef SASRT_MOBILE
			if (!TimeAttack_HasLights(m_viewColumn))
#endif
			textureScenes->SetNewTexture(icon, texture);
		}
		else if (medal == 2)
		{
			const unsigned int timeAttackMessageTextWt = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_MESSAGE_TEXT_WT].m_hashes[m_viewColumn];
			SceneManager* const textScenes = ToolSceneManager();
			textScenes->ChangeTextObjectString(timeAttackMessageTextWt, HASH_LAP_FINAL);
#ifdef SASRT_MOBILE
			if (TimeAttack_HasLights(m_viewColumn))
			{
				SetLightColour(0xFF0000FF);
			}
#endif
			const unsigned int strike2 = g_HUDObjectNames[HUD::HUD_OBJ_STRIKE_2].m_hashes[m_viewColumn];
			SceneManager* const showScenes = ToolSceneManager();
			showScenes->ShowObject(strike2, true);
			const unsigned int icon = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_WT_HEAD_3].m_hashes[m_viewColumn];
			const unsigned int texture = m_targetIcon;
			SceneManager* const textureScenes = ToolSceneManager();
#ifdef SASRT_MOBILE
			if (!TimeAttack_HasLights(m_viewColumn))
#endif
			textureScenes->SetNewTexture(icon, texture);
		}
		else if (medal == -1)
		{
			m_messageTimer = 3.0f;
			return;
		}
		const unsigned int timeAttackMessageTextWt = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_MESSAGE_TEXT_WT].m_hashes[m_viewColumn];
		SceneManager* const showScenes = ToolSceneManager();
		showScenes->ShowObject(timeAttackMessageTextWt, true);
#ifdef SASRT_MOBILE
		if (TimeAttack_HasLights(m_viewColumn))  // (not in the original: the iOS version's slides in)
		{
			const HudRequests::Unnoted unnoted;
			showScenes->PlayObjectAnimByHash(timeAttackMessageTextWt, Hash("TIMEATTACKMESSAGE_ON_START"), Hash("TIMEATTACKMESSAGE_ON_END"), PLAYBACK_LINEAR, true);
		}
#endif
		m_messageTimer = 3.0f;
	}

	void HUDObject_GMTimeAttackWT::Update(float deltaTime)
	{
		if (m_on == 0)
		{
			return;
		}

		HUDObject::Update(deltaTime);

		if (m_messageTimer > 0.0f)
		{
			m_messageTimer = m_messageTimer - deltaTime;
			if (m_messageTimer <= 0.0f)
			{
				const unsigned int popOut = g_HUDObjectNames[HUD::HUD_OBJ_POP_OUT].m_hashes[m_viewColumn];
				ToolSceneManager()->PlayObjectAnimByHash(popOut, HUDHash_ANIM_ON_END, HUDHash_KEYFRAME_0, PLAYBACK_LINEAR, true);
			}
		}
		else
		{
			const unsigned int timeAttackMessageTextWt = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_MESSAGE_TEXT_WT].m_hashes[m_viewColumn];
			ToolSceneManager()->HideObject(timeAttackMessageTextWt, true);
		}
	}

	void HUDObject_GMTimeAttackWT::SetIcons(unsigned int target, unsigned int medal)
	{
		const unsigned int ghostIconWt = g_HUDObjectNames[HUD::HUD_OBJ_GHOST_ICON_WT].m_hashes[m_viewColumn];
		ToolSceneManager()->SetNewTexture(ghostIconWt, medal);
		const unsigned int timeCentralLapWtHead = g_HUDObjectNames[HUD::HUD_OBJ_TIME_CENTRAL_LAP_WT_HEAD].m_hashes[m_viewColumn];
		ToolSceneManager()->SetNewTexture(timeCentralLapWtHead, medal);
		const unsigned int strike1 = g_HUDObjectNames[HUD::HUD_OBJ_STRIKE_1].m_hashes[m_viewColumn];
		ToolSceneManager()->HideObject(strike1, true);
		const unsigned int strike2 = g_HUDObjectNames[HUD::HUD_OBJ_STRIKE_2].m_hashes[m_viewColumn];
		ToolSceneManager()->HideObject(strike2, true);
		const unsigned int strike3 = g_HUDObjectNames[HUD::HUD_OBJ_STRIKE_3].m_hashes[m_viewColumn];
		ToolSceneManager()->HideObject(strike3, true);

		m_targetIcon = target;
#ifdef SASRT_MOBILE
		m_medals = 0;
		if (TimeAttack_HasLights(m_viewColumn))
		{
			SetLightColour(0xFF00FF00);
			return;
		}
#endif

		const unsigned int timeAttackWtHead1 = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_WT_HEAD_1].m_hashes[m_viewColumn];
		ToolSceneManager()->SetNewTexture(timeAttackWtHead1, target);
		const unsigned int timeAttackWtHead2 = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_WT_HEAD_2].m_hashes[m_viewColumn];
		ToolSceneManager()->SetNewTexture(timeAttackWtHead2, kTexture_Blank);
		const unsigned int timeAttackWtHead3 = g_HUDObjectNames[HUD::HUD_OBJ_TIME_ATTACK_WT_HEAD_3].m_hashes[m_viewColumn];
		ToolSceneManager()->SetNewTexture(timeAttackWtHead3, kTexture_Blank);
	}

	// 0x007146E0 folded into HUD::HUDObject_GMTimeAttack::InternalReset on PC (identical code)
	void HUDObject_GMTimeAttackWT::InternalReset()
	{
		sprintf_s(m_text0->m_pBuffer, m_text0->m_uSize, "");
		sprintf_s(m_time->m_pBuffer, m_time->m_uSize, "");
		sprintf_s(m_target->m_pBuffer, m_target->m_uSize, "");
		sprintf_s(m_delta->m_pBuffer, m_delta->m_uSize, "");
		sprintf_s(m_text4->m_pBuffer, m_text4->m_uSize, "");
	}

	// 0x00714750 folded into HUD::HUDObject_GMTimeAttack::Reset on PC (identical code): hides the
	// object and empties the texts
	void HUDObject_GMTimeAttackWT::Reset()
	{
		Hide(1);
		InternalReset();
	}
}
