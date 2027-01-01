// The race itself. Entering starts the race (MSG_RACE_START, the viewports, RaceHandler::StartRace),
// shows the HUD unless the game manager hides it, sets the engine kill switches and the race mixing
// state, starts recording or playing the network replay (the game config's replay mode:
// EReplayMode_Recording / EReplayMode_Playing)
// and, when the config forces the race complete (a test option), ends it straight away (StateID_ManageRaceEnd,
// the race end). Every update runs the race bookkeeping (BaseUpdate), removes the countdown scene
// once its GO group has finished, and goes to the race end when the time is up (a time limit is
// set and the race time has reached it), the result is decided or anybody has finished. Leaving
// removes the countdown, saves a replay being recorded and stops cloning the HUD to the second
// screen. BaseUpdate also runs the on-screen steering stick of each racer using the tablet's
// alternative control: a touch places it, a steering button moves its knob, and a stick left
// alone goes back to its default place.
#include "Libraries/SeSumoTool/SumoTool/Siff/ObjectEntry.h"
#include "ToolSceneManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneEntry.h"
#include "ControlScheme.h"
#ifdef SASRT_MOBILE
#include "TouchLayout.h"
#endif
#include "Libraries/SeSumoTool/SumoToolEm/ST_EmSumoToolManager.h"
#include "Libraries/Race/Source/RacingGame/GameAudioManager.h"
#include "GameConfig.h"
#include "GameManager.h"
#include "GameStatePlayGame.h"
#include "MessageManager.h"
#include "Libraries/Race/Source/RacingGame/RaceHandler.h"
#include "RaceNetReplay.h"
#include "RaceNetworkManager.h"
#include "Racer.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneManager.h"
#include "SeCore/Common/SeClockManager.h"
#include "SecondaryScreenManager.h"
#ifdef SASRT_MOBILE
#include "SlInput/Common/SlTouchPad_Platform.h"
extern SlTouchPad_Platform* g_SlInput_Platform_touchPad;
#endif
#include "SlInput/Common/SlGamepad.h"
#include "SlInput/Common/SlTouchPad.h"
#include "User.h"
#include "World.h"
#include "HUDManager.h"
#include "HUDObjectNames.h"
#include "Libraries/Race/Source/RacingGame/HudMsgParam.h"
#include "SlInput/Common/SlTouchPad.inl"
#include "Libraries/SeSumoTool/SumoTool/Hash.h"
#include "VehicleAudioTweaks.h"
#include "SeCore/Common/SeTickRate.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SiffScreenFit.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/TouchMode.h"
#include <float.h>
#include <math.h>
#include "SlMaths/Common/SlMathsConstants.h"

namespace
{
	// The steering stick's messages to the view's HUD. Their parameters are arrays of values or of pointers.

	const float kSteeringResetSeconds = 0.75f;
	const double kKnobReach = 0.75;
	const double kTouchUnits = 1000.0;
	const double kQuarterTurn = 1.5707964f;
}

void GameState_PlayGame::OnEnter()
{
	SeTickRate::g_statRace = 2;  // not in the original game: the self-test log's race state (racing)
	::MessageManager::Send(MSG_RACE_START, 0, 0, 4, 1);
	m_resultState = 0;
	m_startTimeLimit = 60.0f;
	m_timeLimit = 60.0f;
	m_elapsedTime = 0.0f;
	m_steeringIdleTime = 0.0f;
	RaceHandler::SetGameViewports();
	RaceHandler::StartRace();
	if (GameManager::ms_pSE_RTTI_SINGLETON == 0 || GameManager::ms_pSE_RTTI_SINGLETON->m_hudHidden == 0)
	{
		RaceHandler::m_pWorld->m_pHUDManager->ShowHud();
	}
	RaceHandler::m_pWorld->m_pAudioManager->SetUpEngineKillSwitches();
	RaceHandler::m_pWorld->m_pAudioManager->SetMixingState(AudioState_Normal_DEFAULT);
	RaceNetReplay* const replay = RaceNetworkManager::ms_pSE_RTTI_SINGLETON->m_pReplay;
	if (replay != 0)
	{
		if (GameManager::m_GameConfig.m_replayMode == EReplayMode_Recording)
		{
			replay->StartRecording();
		}
		else if (GameManager::m_GameConfig.m_replayMode == EReplayMode_Playing)
		{
			replay->StartPlaying();
		}
	}
	if (GameManager::m_GameConfig.m_forceRaceComplete != 0)
	{
		RaceHandler::m_pWorld->m_pHUDManager->HideHud();
		RaceHandler::ForceRaceComplete();
		GotoState(StateID_ManageRaceEnd);
	}
}

void GameState_PlayGame::OnExit()
{
	SeTickRate::g_statRace = 3;  // not in the original game: the self-test log's race state (after the race)
	if (EmSumoToolManager::ms_pSE_RTTI_SINGLETON != 0 && EmSumoToolManager::ms_pSE_RTTI_SINGLETON->GetSceneManager()->IsSceneCreated(Hash("COUNTDOWN")))
	{
		EmSumoToolManager::ms_pSE_RTTI_SINGLETON->GetSceneManager()->KillScene(Hash("COUNTDOWN"));
	}
	RaceNetReplay* const replay = RaceNetworkManager::ms_pSE_RTTI_SINGLETON->m_pReplay;
	if (replay != 0 && replay->IsRecording())
	{
		replay->Stop();
		replay->SaveReplay();
	}
	SecondaryScreenManager::ms_pSE_RTTI_SINGLETON->SetCloneRenderList(0, 0xFFFFFFFF);
}

#ifdef SASRT_MOBILE
const SlTouch* ControlTouch_FindSteering(const SlTouchPad* pad);  // ControlScheme.cpp
#endif

// the knob follows the touch, kept inside three quarters of the stick's ellipse
static void GameStatePlayGame_KnobFollowsTouch(HUD::HUDManager* hud, unsigned int view, SlGamepad* gamepad, const CObjectEntry* map, bool newest)
{
	const SiffTransform& size = map->m_pScene->m_transforms[3];   // name guessed
	float stickX = -1.0f;
	float stickY = -1.0f;
	float radiusX = -1.0f;
	float radiusY = -1.0f;
	const HUD::MsgParam stick[4] = { HUD::MsgParam(&stickX), HUD::MsgParam(&stickY), HUD::MsgParam(&radiusX), HUD::MsgParam(&radiusY) };
	hud->HandleMessage(HUD::HUD_MSG_TABLET_STEERING_RANGE, view, stick, 4);
	if (stickX == -1.0f && stickY == -1.0f && radiusX == -1.0f && radiusY == -1.0f)
	{
		return;
	}
	radiusX = static_cast<float>(radiusX * kKnobReach);
	radiusY = static_cast<float>(radiusY * kKnobReach);
	if (gamepad->m_touchConnected == 0 || gamepad->m_pTouchPads[0] == 0)
	{
		return;
	}
#ifdef SASRT_MOBILE
	const SlTouch* const touch = ControlTouch_FindSteering(gamepad->m_pTouchPads[0]);
#else
	const SlTouch* touch = 0;
	{
		float least = FLT_MAX;
		for (unsigned int i = 0; i < gamepad->m_pTouchPads[0]->m_eventCounts[3]; ++i)
		{
			const SlTouch* const candidate = gamepad->m_pTouchPads[0]->GetTouch(gamepad->m_pTouchPads[0]->GetDragRange(i), 0);
			if (candidate != 0 && candidate->m_startX < least)
			{
				least = candidate->m_startX;
				touch = candidate;
			}
		}
	}
#endif
	if (touch == 0)
	{
		return;
	}
	float touchedX = touch->m_x;
	float touchedY = touch->m_y;
#ifdef SASRT_MOBILE
	if (newest && gamepad->m_pTouchPads[0] == g_SlInput_Platform_touchPad)
	{
		g_SlInput_Platform_touchPad->GetNewestPosition(touch->m_startId, &touchedX, &touchedY);
	}
#endif
	float hudX = static_cast<float>(touchedX / kTouchUnits);
	float hudY = static_cast<float>(touchedY / kTouchUnits);
	SiffScreenFit::PointFromScreen(&hudX, &hudY);  // not in the original
	const float touchX = hudX;
	const float touchY = static_cast<float>(hudY - ((size.m_matrix[4] - 1.0f) * 0.5f * map->m_pScene->m_transforms[2].m_matrix[4]));
	const float offsetX = touchX - stickX;
	const float offsetY = touchY - stickY;
	SlSimdMath::SlVec offset(offsetX, offsetY, 0.0f, 1.0f);
#ifdef SASRT_MOBILE
	// inside the range's circle (an ellipse in the screen's units)
	const float outX = offsetX / radiusX;
	const float outY = offsetY / radiusY;
	const float distance = sqrtf(outX * outX + outY * outY);
	const float reach = 1.0f;
#else
	const float angle = static_cast<float>(atan2f(offsetX, offsetY) + kQuarterTurn);
	const float edgeY = sinf(angle) * radiusY;
	const float edgeX = cosf(angle) * radiusX;
	const float reach = sqrtf(edgeX * edgeX + edgeY * edgeY);
	const float distance = SlSimdMath::Sqrt(SlSimdMath::LengthSq3(offset)).X();
#endif
	if (distance > reach)
	{
		offset = offset * SlSimdMath::SlVec::Splat(reach / distance);
	}
	SlSimdMath::SlVector4 clamped;
	offset.Store(clamped);
	const HUD::MsgParam knob[2] = { HUD::MsgParam(clamped.X() + stickX), HUD::MsgParam(clamped.Y() + stickY) };
	hud->HandleMessage(HUD::HUD_MSG_TABLET_STEERING_SET_STICK, view, knob, 2);
}

#ifdef SASRT_MOBILE
// Not in the original: the knob goes to the finger's newest place at each display frame, before the HUD's update there
// (World_FrameUpdate). It was set at the 60 Hz tick only, which shows a place twice now and then and skips the next.
static bool s_knobFollows[32];  // by racer: whether the last update had the knob under the finger

void GameStatePlayGame_KnobFrameUpdate()
{
	if (RaceHandler::m_pWorld == 0)
	{
		return;
	}
	for (int i = 0; i < RaceHandler::m_iNumActiveRacers && i < 32; ++i)
	{
		Racer* const racer = s_knobFollows[i] ? RaceHandler::GetCar(i) : 0;
		SlGamepad* const gamepad = racer != 0 ? racer->GetGamepad() : 0;
		const CObjectEntry* const map = racer != 0 ?
			ToolSceneManager()->GetSumoObject(g_HUDObjectNames[HUD::HUD_OBJ_TABLET_STEERING].m_hashes[racer->m_view]) : 0;
		if (map != 0 && gamepad != 0)
		{
			GameStatePlayGame_KnobFollowsTouch(RaceHandler::m_pWorld->m_pHUDManager, racer->m_view, gamepad, map, true);
		}
	}
}
#endif

// The race bookkeeping, then the steering stick of everybody local on the tablet's alternative control.
void GameState_PlayGame::BaseUpdate()
{
	RaceHandler::UpdateTimers();
	RaceHandler::UpdateRacerInfos();
	RaceHandler::UpdateRaceCompleteStatus();
	RaceHandler::UpdateCurrentPositions();
	if (RaceHandler::m_pWorld == 0)
	{
		return;
	}
	HUD::HUDManager* const hud = RaceHandler::m_pWorld->m_pHUDManager;
	for (int i = 0; i < RaceHandler::m_iNumActiveRacers; ++i)
	{
#ifdef SASRT_MOBILE
		if (i < 32)
		{
			s_knobFollows[i] = false;
		}
#endif
		Racer* const racer = RaceHandler::GetCar(i);
		if (racer == 0 || racer->m_control == EControlType_AI || racer->m_control == EControlType_RemoteAI || racer->m_control == EControlType_Remote)
		{
			continue;
		}
		const unsigned int view = racer->m_view;
		const CObjectEntry* const map = ToolSceneManager()->GetSumoObject(g_HUDObjectNames[HUD::HUD_OBJ_TABLET_STEERING].m_hashes[view]);
		SlGamepad* const gamepad = racer->GetGamepad();
		if (map == 0 || racer->m_pUser == 0 || gamepad == 0 || racer->m_pUser->m_controlOptions.GetActiveAltControl() != UserControlOptions::kAltControl_Touch)
		{
			continue;
		}
		const SiffTransform& size = map->m_pScene->m_transforms[3];   // name guessed
		if (racer->GetControlScheme()->GetInputAmount(eControlFunction_SteerRight, racer->GetGamepad(), eControlButtonType_Down, 0) != 0.0f ||
			racer->GetControlScheme()->GetInputAmount(eControlFunction_SteerLeft, racer->GetGamepad(), eControlButtonType_Down, 0) != 0.0f)
		{
			m_steeringIdleTime = 0.0f;
			GameStatePlayGame_KnobFollowsTouch(hud, view, gamepad, map, false);
#ifdef SASRT_MOBILE
			if (i < 32)
			{
				s_knobFollows[i] = true;
			}
#endif
			continue;
		}
		if (gamepad->m_touchConnected == 0 || gamepad->m_pTouchPads[0] == 0)
		{
			continue;
		}

		// Not steering: a touch offers itself to the stick; once one has been taken and the stick has been
		// left long enough it goes back to its default place. The knob returns to the stick.
		// the touch that began furthest left, where the stick is
#ifdef SASRT_MOBILE
		const SlTouch* const touch = ControlTouch_FindSteering(gamepad->m_pTouchPads[0]);
#else
		const SlTouch* touch = 0;
		{
			float least = FLT_MAX;
			for (unsigned int i = 0; i < gamepad->m_pTouchPads[0]->m_eventCounts[3]; ++i)
			{
				const SlTouch* const candidate = gamepad->m_pTouchPads[0]->GetTouch(gamepad->m_pTouchPads[0]->GetDragRange(i), 0);
				if (candidate != 0 && candidate->m_startX < least)
				{
					least = candidate->m_startX;
					touch = candidate;
				}
			}
		}
#endif
		// not in the original: as the iOS version, a new touch on the left half of the screen, off the wheel, brings the
		// wheel under it; with the Windows version's buttons only when the player wants that
#ifdef SASRT_MOBILE
		const bool isMobileWheel = TouchMode::IsMobile() || !TouchEdits::WheelStays();
		if (isMobileWheel && touch != 0 && touch->m_startX < kTouchUnits * 0.5)
		{
			if (m_steeringIdleTime >= TouchLayout::kMoveSeconds)
			{
				float touchedX = static_cast<float>(touch->m_startX / kTouchUnits);
				float touchedY = static_cast<float>(touch->m_startY / kTouchUnits);
				SiffScreenFit::PointFromScreen(&touchedX, &touchedY);
				touchedY -= (size.m_matrix[4] - 1.0f) * 0.5f * map->m_pScene->m_transforms[2].m_matrix[4];
				int moved = 0;
				const HUD::MsgParam at[3] = { HUD::MsgParam(touchedX), HUD::MsgParam(touchedY), HUD::MsgParam(&moved) };
				hud->HandleMessage(HUD::HUD_MSG_TABLET_DRAG_BUTTONS, view, at, 3);
				m_steeringIdleTime = 0.0f;
			}
		}
		else if (isMobileWheel)
		{
			m_steeringIdleTime += SeClockManager::ms_pSE_RTTI_SINGLETON->m_frameTime;
		}
		else
#endif
		if (touch != 0)
		{
			int handled = 0;
			float touchedX = static_cast<float>(touch->m_startX / kTouchUnits);
			float touchedY = static_cast<float>(touch->m_startY / kTouchUnits);
			SiffScreenFit::PointFromScreen(&touchedX, &touchedY);  // not in the original
			const HUD::MsgParam touched[3] = { HUD::MsgParam(touchedX),
				HUD::MsgParam(touchedY - (size.m_matrix[4] - 1.0f) * 0.5f * map->m_pScene->m_transforms[2].m_matrix[4]), HUD::MsgParam(&handled) };
			hud->HandleMessage(HUD::HUD_MSG_TABLET_STEERING_HIT_TEST, view, touched, 3);
			if (handled != 1)
			{
				m_steeringIdleTime += SeClockManager::ms_pSE_RTTI_SINGLETON->m_frameTime;
			}
			else if (m_steeringIdleTime >= kSteeringResetSeconds)
			{
				hud->HandleMessage(HUD::HUD_MSG_TABLET_DRAG_BUTTONS, view, touched, 3);
				m_steeringIdleTime = 0.0f;
			}
		}
		else
		{
			m_steeringIdleTime += SeClockManager::ms_pSE_RTTI_SINGLETON->m_frameTime;
		}
		float stickX = -1.0f;
		float stickY = -1.0f;
		float radiusY = -1.0f;
		float radiusX = -1.0f;
		const HUD::MsgParam stick[4] = { HUD::MsgParam(&stickX), HUD::MsgParam(&stickY), HUD::MsgParam(&radiusY), HUD::MsgParam(&radiusX) };
		hud->HandleMessage(HUD::HUD_MSG_TABLET_STEERING_RANGE, view, stick, 4);
		const HUD::MsgParam knob[2] = { HUD::MsgParam(stickX), HUD::MsgParam(stickY) };
		hud->HandleMessage(HUD::HUD_MSG_TABLET_STEERING_SET_STICK, view, knob, 2);
	}
}

void GameState_PlayGame::OnUpdate()
{
	BaseUpdate();
	if (EmSumoToolManager::ms_pSE_RTTI_SINGLETON->GetSceneManager()->IsSceneCreated(Hash("COUNTDOWN")))
	{
		if (EmSumoToolManager::ms_pSE_RTTI_SINGLETON->GetSceneManager()->IsObjectAnimFinished(Hash("COUNTDOWN\\GO_GROUP")))
		{
			EmSumoToolManager::ms_pSE_RTTI_SINGLETON->GetSceneManager()->KillScene(Hash("COUNTDOWN"));
			SecondaryScreenManager::ms_pSE_RTTI_SINGLETON->SetCloneRenderList(0, 0xFFFFFFFF);
		}
	}
	if ((RaceHandler::m_fTimeLimit > 0.0f && RaceHandler::m_RaceTime.m_fTime >= RaceHandler::m_RaceTime.m_fEndTime) ||
		RaceHandler::m_eGameResult != 0 || RaceHandler::m_iNumFinishers > 0)
	{
		GotoState(StateID_ManageRaceEnd);
	}
}
