// Not in the original: the touch buttons of the Android version, as the iOS version has them. The Windows version's buttons
// (TabletObject.cpp) carry them: here they get the iOS version's places, pictures and movements, which TouchLayout.h lists.
#ifdef SASRT_MOBILE
#include "TabletObject.h"
#include "TouchLayout.h"
#include "ToolSceneManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/ObjectEntry.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/OverrideType.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/TouchMode.h"
#include "Libraries/SeSumoTool/SumoToolEm/ST_EmSumoToolManager.h"
#include "Libraries/Race/Source/RacingGame/RaceHandler.h"
#include "Libraries/Race/Source/RacingGame/WeaponHelpers.h"
#include "Libraries/Race/Source/RacingGame/WeaponLauncherManager.h"
#include "Racer.h"
#include "User.h"
#include "World.h"
#include "Inventory.h"
#include "InventorySlot.h"
#include "ServiceList.h"
#include "GenHashTable_ServiceHashes.h"
#include "WeaponManager.h"
#include "HUDObjectNames.h"
#include <math.h>

namespace HUD
{
	void PowerUp_UseTouchCount(unsigned int view, bool touch);  // HUDObject_PowerUp.cpp

	namespace
	{
		// what shows the item: the item display, and for the all star the star bar
		const HUD::ObjectID kDisplays[] = { HUD::HUD_OBJ_WEAPON_V2, HUD::HUD_OBJ_STARBAR_V2 };
		const unsigned int kDisplayCount = sizeof(kDisplays) / sizeof(kDisplays[0]);

		// a display's own place and size, while the touch layout has it elsewhere
		struct OwnPlace
		{
			float m_x;
			float m_y;
			float m_scaleX;
			float m_scaleY;

			void Keep(const CurrentKeyFrameState& state)
			{
				m_x = state.m_x;
				m_y = state.m_y;
				m_scaleX = state.m_scaleX;
				m_scaleY = state.m_scaleY;
			}

			void GiveBack(CurrentKeyFrameState& state) const
			{
				state.m_x = m_x;
				state.m_y = m_y;
				state.m_scaleX = m_scaleX;
				state.m_scaleY = m_scaleY;
			}
		};
		OwnPlace g_displayPlaces[kDisplayCount];

		float Least(float a, float b)
		{
			return a < b ? a : b;
		}

		float Most(float a, float b)
		{
			return a > b ? a : b;
		}

		bool IsShown(unsigned int group)
		{
			const CObjectEntry* const object = ToolSceneManager()->GetSumoObject(group);
			return object != 0 && object->m_shown != 0;
		}

		void SetShown(unsigned int group, bool shown)
		{
			SceneManager* const scenes = ToolSceneManager();
			if (scenes->GetSumoObject(group) == 0 || IsShown(group) == shown)
			{
				return;
			}
			if (shown)
			{
				scenes->ShowObject(group, true);
			}
			else
			{
				scenes->HideObject(group, true);
			}
		}

		// what fires the item that the player has now, or 0 without one
		WeaponLauncherBase* GetLauncher(Racer* racer)
		{
			Inventory* const inventory = racer != 0 ? static_cast<Inventory*>(racer->m_services.GetService(ServiceHash_INVENTORY)) : 0;
			return inventory != 0 ? inventory->GetCurrentWeaponLauncher() : 0;
		}

		// whether the item can be fired forwards and backwards from where the car is now
		bool CanGoBothWays(Racer* racer, int weapon)
		{
			const WeaponSurfaceTypes surface = static_cast<WeaponSurfaceTypes>(WeaponHelpers::GetSurfaceTypeFromDriveMode(racer));
			unsigned int forwards = 1;
			return TouchLayout::HasArrows(weapon) &&
				RaceHandler::m_pWorld->m_pWeaponManager->GetWeaponDefaultDirection(static_cast<WeaponType>(weapon), surface, racer, forwards) != 0;
		}
	}

	void TabletObject::SetPicture(ButtonPart part, unsigned int picture)
	{
		const TouchLayout::Parts* const parts = TouchLayout::GetParts(m_eObjectID);
		if (parts == 0 || m_pictures[part] == picture)
		{
			return;
		}
		const unsigned int objects[kPartCount] = { parts->m_ring, parts->m_dome, parts->m_sign };
		if (ToolSceneManager()->SetNewTexture(objects[part], picture))
		{
			m_pictures[part] = picture;
		}
	}

	// one of the item button's arrows, while they are shown: its pictures one after the other
	void TabletObject::PlaceArrow(ObjectID id, unsigned int firstPicture)
	{
		SceneManager* const scenes = ToolSceneManager();
		const unsigned int group = g_HUDObjectNames[id].m_hashes[m_viewColumn];
		if (scenes->GetSumoObject(group) == 0)
		{
			return;
		}
		float x;
		float y;
		float scale;
		TouchLayout::Get(id, &x, &y, &scale, 1.0f - m_slide / TouchLayout::kChangeFrames);
		// narrower than high: the group's middle stays where it is
		const float narrow = scale * TouchLayout::kArrowsWidth;
		x += (scale - narrow) * 0.0329f;
		const TouchLayout::Parts* const parts = TouchLayout::GetParts(id);
		scenes->SetNewTexture(parts->m_ring, firstPicture + static_cast<unsigned int>(m_arrows / 5.0f));
		scenes->SetNewTexture(parts->m_dome, TouchLayout::kPicture_None);
		scenes->SetNewTexture(parts->m_sign, TouchLayout::kPicture_None);
		SetShown(group, true);
		SetObjectOverride2(id, x, y);
		SetObjectOverride8(id, narrow, scale);
		SumoTool_ShowBesideArea(group);
	}

	// the arrows over and under the item button, while its item can go both ways
	void TabletObject::ShowArrows(bool shown)
	{
		if (shown)
		{
			PlaceArrow(HUD::HUD_OBJ_TABLET_WEAPON_FORWARD, TouchLayout::kPicture_ArrowsUp);
			PlaceArrow(HUD::HUD_OBJ_TABLET_WEAPON_BACKWARD, TouchLayout::kPicture_ArrowsDown);
			return;
		}
		SetShown(g_HUDObjectNames[HUD::HUD_OBJ_TABLET_WEAPON_FORWARD].m_hashes[m_viewColumn], false);
		SetShown(g_HUDObjectNames[HUD::HUD_OBJ_TABLET_WEAPON_BACKWARD].m_hashes[m_viewColumn], false);
	}

	void TabletObject::Show(unsigned int flag)
	{
		if (!IsShown(g_HUDObjectNames[m_eObjectID].m_hashes[m_viewColumn]))
		{
			m_slide = 0.0f;
			m_pictures[0] = m_pictures[1] = m_pictures[2] = 0;
		}
		HUDObject::Show(flag);
	}

	void TabletObject::Hide(unsigned int flag)
	{
		HUDObject::Hide(flag);
		if (m_eObjectID == HUD::HUD_OBJ_TABLET_WEAPON && m_touchLayout)
		{
			ShowArrows(false);
		}
	}

	// a game pad took over: the item display and the star bar go back to their own places, and the display to its own ring
	void TabletObject_LeaveTouchLayout(unsigned int view)
	{
		SceneManager* const scenes = ToolSceneManager();
		PowerUp_UseTouchCount(view, false);
		for (unsigned int i = 0; i < kDisplayCount; ++i)
		{
			const unsigned int display = g_HUDObjectNames[kDisplays[i]].m_hashes[view];
			CurrentKeyFrameState* const state = scenes->GetObjectState(display);
			const unsigned int kept = scenes->GetOverrideType(display);
			if (state == 0 || (kept & OverrideType_Position) == 0)
			{
				continue;
			}
			g_displayPlaces[i].GiveBack(*state);
			scenes->SetOverrideType(display, static_cast<OverrideType>(kept & ~(OverrideType_Position | OverrideType_Scale)));
			if (kDisplays[i] == HUD::HUD_OBJ_WEAPON_V2)
			{
				scenes->ShowObject(g_HUDObjectNames[HUD::HUD_OBJ_WEAPON_BACK_GROUP].m_hashes[view], true);
			}
		}
	}

	// the steering wheel's middle goes to where a thumb came down, inside the iOS version's bounds (TouchLayout.h);
	// 1 when it moved
	int TabletObject::MoveTo(float x, float y)
	{
		CObjectEntry* const area = ToolSceneManager()->GetSumoObject(g_HUDObjectNames[m_object2C].m_hashes[m_viewColumn]);
		if (area == 0 || TouchEdits::WheelStays())
		{
			return 0;
		}
		float corners[8];
		area->GetCornerVerts(corners);
		const SiffScreenFit::Fit fit = SiffScreenFit::Current();
		const float left = SiffScreenFit::First(fit.m_x) + (corners[2] - corners[0]) * 0.5f + TouchLayout::kMoveMargin;
		const float right = SiffScreenFit::FromScreen(TouchLayout::kMoveRight, fit.m_x);
		const float top = TouchLayout::kMoveTop;
		const float bottom = SiffScreenFit::Last(fit.m_y) - (corners[5] - corners[1]) * 0.5f - TouchLayout::kMoveMargin;
		x = Most(left, Least(x, right));
		y = Most(top, Least(y, bottom));
		if ((corners[0] + corners[2]) * 0.5f - m_movedX > right)
		{
			return 0;  // the player has put it further than it goes
		}
		const float dx = x - (corners[0] + corners[2]) * 0.5f;
		const float dy = y - (corners[1] + corners[5]) * 0.5f;
		if (fabsf(dx) < TouchLayout::kMoveLeast && fabsf(dy) < TouchLayout::kMoveLeast)
		{
			return 0;
		}
		m_movedX += dx;
		m_movedY += dy;
		m_x += dx;
		m_y += dy;
		SetOverride2(m_x, m_y);
		return 1;
	}

	// the button's place and size, on its way in from the side after it was shown; false when the layout does not know it
	bool TabletObject::PlaceButton(bool shown, float frames)
	{
		const float all = TouchLayout::kChangeFrames;
		m_slide = shown ? Least(m_slide + frames, all) : 0.0f;
		float x;
		float y;
		float scale;
		if (!TouchLayout::Get(m_eObjectID, &x, &y, &scale, 1.0f - m_slide / all))
		{
			return false;
		}
		m_touchLayout = true;
		m_x = x + m_movedX;
		m_y = y + m_movedY;
		m_scaleX = scale;
		m_scaleY = scale;
		SetOverride2(m_x, m_y);
		SetOverride8(scale, scale);
		SumoTool_ShowBesideArea(g_HUDObjectNames[m_eObjectID].m_hashes[m_viewColumn]);
		return true;
	}

	// the item button: a plus while there is no item, then its blue comes, and a press turns it red
	void TabletObject::ShowItemButton(bool shown, float frames, unsigned int red)
	{
		Racer* const racer = RaceHandler::GetCarForViewport(m_viewColumn);
		WeaponLauncherBase* const launcher = GetLauncher(racer);
		m_item = launcher != 0 ? Least(m_item + frames, TouchLayout::kChangeFrames) : 0.0f;
		const unsigned int blue = static_cast<unsigned int>(m_item + 0.5f);
		unsigned int picture = 0;
		if (launcher != 0)
		{
			picture = blue >= 10 ? 10 + red : (blue < 1 ? 1 : blue);
		}
		SetPicture(kPart_Ring, TouchLayout::kPicture_Item + picture);

		const bool bothWays = launcher != 0 && CanGoBothWays(racer, launcher->m_weaponType);
		m_arrows = bothWays ? fmodf(m_arrows + frames, TouchLayout::kArrowFrames) : 0.0f;
		ShowArrows(shown && bothWays);
		PlaceItemDisplays();
	}

	// the item display, the star bar and the shots stand in the item button
	void TabletObject::PlaceItemDisplays()
	{
		SceneManager* const scenes = ToolSceneManager();
		for (unsigned int i = 0; i < kDisplayCount; ++i)
		{
			const unsigned int display = g_HUDObjectNames[kDisplays[i]].m_hashes[m_viewColumn];
			const CurrentKeyFrameState* const state = scenes->GetObjectState(display);
			float x;
			float y;
			float scale;
			if (state == 0 || !TouchLayout::Get(kDisplays[i], &x, &y, &scale, 1.0f - m_slide / TouchLayout::kChangeFrames))
			{
				continue;
			}
			if ((scenes->GetOverrideType(display) & OverrideType_Position) == 0)
			{
				g_displayPlaces[i].Keep(*state);
			}
			SetObjectOverride2(kDisplays[i], x, y);
			SetObjectOverride8(kDisplays[i], scale, scale);
			SumoTool_ShowBesideArea(display);
		}
		PowerUp_UseTouchCount(m_viewColumn, true);
		SetShown(g_HUDObjectNames[HUD::HUD_OBJ_WEAPON_BACK_GROUP].m_hashes[m_viewColumn], false);  // the display's own ring is the button's here
	}

	// Once a frame: the button as the iOS version has it. False when it stays the Windows version's: a game pad steers, the
	// player chose the Windows buttons, or the layout does not know the button.
	bool TabletObject::ApplyTouchLayout(float deltaTime)
	{
		const Racer* const player = RaceHandler::GetCarForViewport(m_viewColumn);
		const bool tilt = player->IsUsingTiltControls() != 0;
		if (!TouchMode::IsMobile() || (!tilt && player->IsUsingTouchControls() == 0))
		{
			return false;
		}
		TouchLayout::IsTilt() = tilt;
		const unsigned int group = g_HUDObjectNames[m_eObjectID].m_hashes[m_viewColumn];
		if (TouchLayout::IsLeftOut(m_eObjectID))
		{
			SetShown(group, false);
			return true;
		}
		if (m_eObjectID == HUD::HUD_OBJ_TABLET_WEAPON_FORWARD || m_eObjectID == HUD::HUD_OBJ_TABLET_WEAPON_BACKWARD)
		{
			return true;  // the item button's arrows
		}
		const float frames = deltaTime * TouchLayout::kFrameRate;
		const bool shown = IsShown(group);
		if (!PlaceButton(shown, frames))
		{
			return false;
		}

		// the press turns the button red and back
		m_red = m_pressed != 0 ? Least(m_red + frames, TouchLayout::kChangeFrames) : Most(m_red - frames, 0.0f);
		const unsigned int red = static_cast<unsigned int>(m_red + 0.5f);
		SetPicture(kPart_Dome, m_eObjectID == HUD::HUD_OBJ_TABLET_STEERING ? TouchLayout::kPicture_SteerKnob + red : TouchLayout::kPicture_None);
		SetPicture(kPart_Sign, TouchLayout::kPicture_None);
		switch (static_cast<int>(m_eObjectID))
		{
		case HUD::HUD_OBJ_TABLET_STEERING:
			SetPicture(kPart_Ring, TouchLayout::kPicture_SteerArea);
			break;
		case HUD::HUD_OBJ_TABLET_ACCELERATION:
			SetPicture(kPart_Ring, TouchLayout::kPicture_Drift + red);
			break;
		case HUD::HUD_OBJ_TABLET_PAUSE:
			SetPicture(kPart_Ring, TouchLayout::kPicture_Pause + red);
			break;
		case HUD::HUD_OBJ_TABLET_WEAPON:
			ShowItemButton(shown, frames, red);
			break;
		}
		return true;
	}
}
#endif
