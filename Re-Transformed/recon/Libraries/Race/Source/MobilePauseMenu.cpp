#include "MobilePauseMenu.h"

#ifdef SASRT_MOBILE
#include "CSizedStringGen.h"
#include "ErrorHandlingManager.h"
#include "GameModeInformation.h"
#include "GamePause.h"
#include "MobileOptions.h"
#include "MobilePauseScenes.h"
#include "PauseHandler.h"
#include "RaceNetworkManager.h"
#include "Racer.h"
#include "ToolSceneManager.h"
#include "User.h"
#include "Libraries/Race/Source/Frontend/cFrontEndScene.h"
#include "Libraries/Race/Source/Frontend/cTouchMenuHelper.h"
#include "Libraries/Race/Source/RacingGame/RaceHandler.h"
#include "Libraries/Race/Source/RacingGame/cFrontEndManager.h"
#include "Libraries/SeSumoTool/SumoTool/Hash.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/TouchMode.h"
#include <stdio.h>
#include <string.h>

using MobilePauseScenes::Play;
using MobilePauseScenes::PlaySound;

// The objects and key frames below are the iOS version's own, in its scenes. A number is the hash of a name that is not known.
namespace
{
	const unsigned int kMenuScene = Hash("PAUSEMENU");
	const unsigned int kBackerScene = Hash("PAUSE_BACKER");

	const unsigned int kMenuGroup = Hash("PAUSEMENU\\MAIN");
	const unsigned int kBackerGroup = Hash("PAUSE_BACKER\\MAIN");

	const unsigned int kPressStart = Hash("PRESS_START");
	const unsigned int kPressEnd = Hash("PRESS_END");
	const unsigned int kAnimOnStart = Hash("ANIM_ON_START");
	const unsigned int kAnimOnEnd = Hash("ANIM_ON_END");
	const unsigned int kAnimOffStart = Hash("ANIM_OFF_START");
	const unsigned int kAnimOffEnd = Hash("ANIM_OFF_END");

	// The round buttons.
	enum Button
	{
		Button_Resume,
		Button_Options,
		Button_Restart,
		Button_Quit,
		Button_Count
	};

	struct ButtonObjects
	{
		unsigned int m_group; // is pressed: from blue to red
		unsigned int m_ring;  // takes the touch
	};

	const ButtonObjects kButtons[Button_Count] = {
		{ Hash("PAUSEMENU\\RESUME_GROUP"), Hash("PAUSEMENU\\RESUME_RING") },
		{ Hash("PAUSEMENU\\OPTIONS_GROUP"), Hash("PAUSEMENU\\OPTIONS_RING") },
		{ Hash("PAUSEMENU\\RESTART_GROUP"), Hash("PAUSEMENU\\RESTART_RING") },
		{ Hash("PAUSEMENU\\QUIT_GROUP"), Hash("PAUSEMENU\\QUIT_RING") }
	};

	const unsigned int kRestartLabel = 0x67DB6AF7;
	const unsigned int kRestartLabelBox = 0x4619E483;
	const unsigned int kRestartIcon = 0x310DBBC5;
	const unsigned int kRestartText = 0x1E932FAD; // "RESTART" and its price in rings

	// what the port does not have: the restart button for who has too few rings, "get more rings" and "more games"
	const unsigned int kLeftOut[] = { 0x5F330F01, 0x6BC04452, 0xAC63D67F };

	enum State
	{
		State_Closed,
		State_MenuOn,       // the buttons are coming
		State_Menu,
		State_QuitQuestion,
		State_MenuOff,      // the buttons are going, for m_action
		State_Options,
		State_OptionsOff    // they are sliding off
	};

	class Menu : public ITouchMenu
	{
	public:
		Menu() : m_state(State_Closed), m_pHandler(0), m_action(Button_Resume), m_pRestartText(0)
		{
		}

		void Open(PauseHandler* handler);
		void Update();
		void Close();

		virtual void TouchMenu_AreaReleased(unsigned int area) override;

		State m_state;

	private:
		void OpenButtons();
		void ButtonReleased(Button button);
		void CloseButtons(Button action);
		void DoAction();
		void AskQuit();
		static void QuitAnswered(void* menu, int answer);
		void UseTouch();

		PauseHandler* m_pHandler;
		Button m_action;
		CSizedStringGen* m_pRestartText;
	};

	Menu s_menu;

	void Menu::Open(PauseHandler* handler)
	{
		m_pHandler = handler;
		MobilePauseScenes::Create(kBackerScene, PauseHandler::GetPauseRenderList());
		Play(kBackerGroup, kAnimOnStart, kAnimOnEnd, true);
		OpenButtons();
	}

	void Menu::OpenButtons()
	{
		MobilePauseScenes::Create(kMenuScene, PauseHandler::GetPauseRenderList());
		for (unsigned int object : kLeftOut)
		{
			ToolSceneManager()->HideObject(object, true);
		}
		const int mode = GetGameMode();
		if (mode == eGameMode_GrandPrix || mode == eGameMode_Online || mode == eGameMode_PartyPlay)
		{
			ToolSceneManager()->HideObject(kButtons[Button_Restart].m_group, true);
		}
		// "RESTART 200", with a ring: only the word
		const char* const priced = ToolSceneManager()->GetTextString(kMenuScene, kRestartText);
		if (m_pRestartText == 0)
		{
			m_pRestartText = new CSizedStringGen(64);
		}
		if (priced != 0)
		{
			const char* const space = strchr(priced, ' ');
			const size_t length = space != 0 ? static_cast<size_t>(space - priced) : strlen(priced);
			sprintf_s(m_pRestartText->m_pBuffer, m_pRestartText->m_uSize, "%.*s", static_cast<int>(length), priced);
			ToolSceneManager()->ChangeTextObjectString(kRestartLabel, m_pRestartText);
			// without the price's line the icon and the word go as low as on the button to resume
			MobilePauseScenes::Place(kRestartLabel, 4.5f, 51.0f);
			MobilePauseScenes::Place(kRestartIcon, -72.0f, -115.0f);
			// "RECOMMENCER" is wider than the box
			MobilePauseScenes::WidenTextBox(kRestartLabel, kRestartLabelBox, 190.0f);
		}
		Play(kMenuGroup, kAnimOnStart, kAnimOnEnd, true);
		m_state = State_MenuOn;
	}

	void Menu::ButtonReleased(Button button)
	{
		PlaySound(cFrontEndScene::kSound_Select);
		if (button == Button_Quit)
		{
			AskQuit();
		}
		else
		{
			CloseButtons(button);
		}
	}

	void Menu::AskQuit()
	{
		const unsigned int question = Hash("kQUIT");
		PopUpManager* const popUps = PopUpManager::ms_pSE_RTTI_SINGLETON;
		popUps->PostOpenRequest(question, QuitAnswered, this, RaceHandler::GetCar(m_pHandler->m_racer)->m_control, 0, 0, -1, 0);
		popUps->SetBackIndex(question, 0);
		m_state = State_QuitQuestion;
	}

	void Menu::QuitAnswered(void* menu, int answer)
	{
		Menu* const self = static_cast<Menu*>(menu);
		if (self->m_state != State_QuitQuestion)
		{
			return;
		}
		self->m_state = State_Menu;
		if (answer == 1)
		{
			self->CloseButtons(Button_Quit);
		}
		else
		{
			self->UseTouch();
		}
	}

	void Menu::CloseButtons(Button action)
	{
		PlaySound(cFrontEndScene::kSound_LargePaneOff);
		if (action != Button_Options)
		{
			Play(kBackerGroup, kAnimOffStart, kAnimOffEnd, true);
		}
		Play(kMenuGroup, kAnimOffStart, kAnimOffEnd, false);
		Play(kButtons[action].m_group, kPressStart, kPressEnd, true);
		m_action = action;
		m_state = State_MenuOff;
	}

	void Menu::DoAction()
	{
		PauseHandler* const handler = m_pHandler;
		switch (m_action)
		{
		case Button_Options:
			MobilePauseScenes::Kill(kMenuScene);
			MobileOptions::Open(RaceHandler::GetCar(handler->m_racer)->m_pUser, PauseHandler::GetPauseRenderList(), true);
			m_state = State_Options;
			break;
		case Button_Restart:
			handler->EndPauseImmediately(0, 1);
			RaceHandler::RestartRace();
			break;
		case Button_Quit:
			handler->QuitRace(0);
			break;
		default:
			handler->EndPauseImmediately(1, 1);
			break;
		}
	}

	void Menu::UseTouch()
	{
		MobilePauseScenes::ClearAreas();
		for (int button = 0; button < Button_Count; ++button)
		{
			MobilePauseScenes::AddArea(kButtons[button].m_ring, button);
		}
		MobilePauseScenes::StartTouch(this);
	}

	void Menu::TouchMenu_AreaReleased(unsigned int area)
	{
		if (m_state == State_Menu)
		{
			ButtonReleased(static_cast<Button>(area));
		}
	}

	void Menu::Update()
	{
		cFrontEndManager* const frontEnd = cFrontEndManager::ms_pSE_RTTI_SINGLETON;
		const Racer* const racer = RaceHandler::GetCar(m_pHandler->m_racer);
		const unsigned int buttons = racer != 0 ? frontEnd->GetControllerState(static_cast<unsigned int>(racer->m_control)) : 0;
		const bool back = (buttons & (cFrontEndManager::Button_Start | cFrontEndManager::Button_Cancel)) != 0; // the device's back key
		switch (m_state)
		{
		case State_MenuOn:
			if (ToolSceneManager()->IsObjectAnimFinished(kMenuGroup))
			{
				m_state = State_Menu;
				UseTouch();
			}
			break;
		case State_Menu:
			frontEnd->m_pTouchHelperPtr->Update(false);
			if (back && m_state == State_Menu)
			{
				ButtonReleased(Button_Resume);
			}
			break;
		case State_MenuOff:
			if (ToolSceneManager()->IsObjectAnimFinished(kMenuGroup))
			{
				DoAction();
			}
			break;
		case State_Options:
		case State_OptionsOff:
			if (MobileOptions::Update(back) != MobileOptions::Exit_None)
			{
				m_pHandler->EndPauseImmediately(1, 1);
			}
			else if (m_state == State_Options && MobileOptions::IsLeaving())
			{
				Play(kBackerGroup, kAnimOffStart, kAnimOffEnd, true);
				m_state = State_OptionsOff;
			}
			break;
		default:
			break;
		}
	}

	void Menu::Close()
	{
		if (m_state == State_Closed)
		{
			return;
		}
		m_state = State_Closed;
		MobileOptions::Close();
		MobilePauseScenes::StopTouch(this);
		MobilePauseScenes::Kill(kMenuScene);
		MobilePauseScenes::Kill(kBackerScene);
	}
}

namespace MobilePauseMenu
{
	bool IsWanted(int racerIndex)
	{
		if (!TouchMode::IsMobile() || RaceHandler::GetNumLocalHumanRacers() != 1)
		{
			return false;
		}
		const Racer* const racer = RaceHandler::GetCar(racerIndex);
		if (racer == 0 || racer->m_pUser == 0 || racer->m_pUser->m_controlOptions.GetActiveAltControl() == UserControlOptions::kAltControl_Pad)
		{
			return false;
		}
		return MobilePauseScenes::Load();
	}

	void Prepare()
	{
		if (TouchMode::IsMobile())
		{
			MobilePauseScenes::Load();
		}
	}

	void Open(PauseHandler* handler)
	{
		s_menu.Open(handler);
	}

	bool IsOpen()
	{
		return s_menu.m_state != State_Closed;
	}

	void Update()
	{
		s_menu.Update();
	}

	void Close()
	{
		s_menu.Close();
	}
}
#endif
