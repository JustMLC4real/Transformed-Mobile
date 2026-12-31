#include "cOptionsMobile.h"
#include "cOptions.h"
#include "Libraries/Race/Source/RacingGame/cFrontEndManager.h"
#include "SlCore/Common/MemAllocNew.h"

#ifdef SASRT_MOBILE
#include "cMainMenuScene.h"
#include "cOptionsCredits.h"
#include "Libraries/MemoryCard/Common/SeMemoryCardManager.h"
#include "Libraries/Race/Source/GameManager.h"
#include "Libraries/Race/Source/MobilePauseScenes.h"
#include "Libraries/Race/Source/RaceNetworkManager.h"
#include "Libraries/Race/Source/User.h"
#include "Libraries/Race/Source/UserManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/TouchMode.h"

namespace
{
	User* GetUser()
	{
		return GameManager::ms_pSE_RTTI_SINGLETON->m_pUserManager->GetOrAddUser(cFrontEndManager::m_MasterPlayerDevice);
	}

	bool IsWanted()
	{
		return TouchMode::IsMobile() && GetUser()->m_controlOptions.GetActiveAltControl() != UserControlOptions::kAltControl_Pad &&
			MobilePauseScenes::Load();
	}
}

void cOptionsMobile::PreUpdate()
{
	cFrontEndManager* const frontEnd = cFrontEndManager::ms_pSE_RTTI_SINGLETON;
	frontEnd->PlayFEMusic(cFrontEndManager::FE_Music_Options, OutputRouting_Main);
	if (static_cast<char>(frontEnd->m_inTransition) != 0)
	{
		frontEnd->FinishTransition();
	}
	if (frontEnd->HasTransitionFinished())
	{
		frontEnd->KillTransitionScene();
		MobileOptions::Open(GetUser(), 0, false);
		NextState();
	}
}

void cOptionsMobile::Update()
{
	const unsigned int buttons = cFrontEndManager::ms_pSE_RTTI_SINGLETON->GetControllerState(cFrontEndManager::m_MasterPlayerDevice);
	m_exit = MobileOptions::Update((buttons & cFrontEndManager::Button_Cancel) != 0);
	if (m_exit != MobileOptions::Exit_None)
	{
		NextState();
	}
}

// waits for the save
void cOptionsMobile::PostUpdate()
{
	if (SeMemoryCardManager::ms_pSE_RTTI_SINGLETON->m_state == SeMemoryCardManager::kState_Idle)
	{
		NextState();
	}
}

void cOptionsMobile::ClearData()
{
	MobileOptions::Close();
}

void cOptionsMobile::Finish()
{
	if (m_exit == MobileOptions::Exit_Credits)
	{
		cFrontEndManager::ms_pSE_RTTI_SINGLETON->AddScene("cOptionsCredits", new (kMemAlloc) cOptionsCredits(), 3);
	}
	else
	{
		cFrontEndManager::ms_pSE_RTTI_SINGLETON->AddScene("cMainMenuScene", new (kMemAlloc) cMainMenuScene(), 3);
	}
}
#endif

void cOptionsMobile::AddOptionsScene()
{
#ifdef SASRT_MOBILE
	if (IsWanted())
	{
		cFrontEndManager::ms_pSE_RTTI_SINGLETON->AddScene("cOptionsMobile", new (kMemAlloc) cOptionsMobile(), 3);
		return;
	}
#endif
	cFrontEndManager::ms_pSE_RTTI_SINGLETON->AddScene("cOptions", new (kMemAlloc) cOptions(), 3);
}
