#pragma once
// Not in the original: the race HUD of the iOS version (position, lap counter, name tags, timers, messages), for the Android
// version. It is not part of the game's files: the app makes hud_ios.bin on the device from the player's own copy of the iOS
// version (mobile/host/art/race_screen.cpp), and it lies in the game's folder beside touch_ios.tex, which has its
// pictures and letters (TouchPictures.h).
// The objects of the two versions have the same names: those of the file go in front of the Windows version's in the HUD's load
// set (SiffObjectDefManager looks in its newest library first), with key frames and fonts of their own names. Without the
// file the HUD keeps the Windows version's look.
// With a game pad the race has the Windows version's screen, whatever the player chose for touch: the file's objects step aside
// (Use) and the scene is made anew (HUDInstance::ChangeScreen).
// The track's introduction has a file of its own of the same kind, intro_ios.bin; its text uses the race HUD's letters.
#include "SiffScreenFit.h"

class SiffLoadSet;
class CKeyFrameEntry;
namespace Siff { namespace Object { struct Header; struct TableEntry; } }

namespace HudOverlay
{
	const unsigned int kLapText = 0xA8AF411B;  // HUD_1PLAYER_P1\LAP_TITLE: the whole "LAP 1/3"
	const unsigned int kLapString = 0xCA18D1F2;  // the Windows version's "LAP"
	const unsigned int kTextScene = 0xD3C28454;  // HUD_1PLAYER_P1

	enum Screen
	{
		kScreen_Race,
		kScreen_Intro,
		kScreenCount
	};

	// the iOS version's scene keeps its size in pixels, 768 of 640 high on a 16:9 screen
	const float kSceneScale = 768.0f / 640.0f;

	// how far a part goes to the screen's edge: left or top -1, right or bottom 1
	inline float EdgeShift(int side, const SiffScreenFit::Axis& axis)
	{
		return side < 0 ? SiffScreenFit::First(axis) : (side > 0 ? SiffScreenFit::Last(axis) - 1.0f : 0.0f);
	}

	// a place on the 16:9 area goes to the same distance from the screen's nearest corner, or stays in the middle (the
	// button to pause); always true
	inline bool MoveToCorner(float* x, float* y)
	{
		const SiffScreenFit::Fit fit = SiffScreenFit::Current();
		*x += EdgeShift(*x > 0.6f ? 1 : (*x < 0.4f ? -1 : 0), fit.m_x);
		*y += EdgeShift(*y > 0.5f ? 1 : -1, fit.m_y);
		return true;
	}

	// a load set got an object library: its parts go to the screen's edges, and the file's objects in front of it
	void ObjectsLoaded(const Siff::Object::Header* library, SiffLoadSet* loadSet);
	// whether the screens made from here on have the file's objects
	void Use(bool isUsed);
	bool IsUsed();
	// an object in a library, or 0
	const Siff::Object::TableEntry* FindEntry(const Siff::Object::Header* library, unsigned int id);
	// whether these are the race HUD's objects
	bool IsRaceHud(const Siff::Object::Header* library);
	// the load set's fonts are in, its textures before them
	void FontsLoaded(SiffLoadSet* loadSet);
	// a load set goes: the file's objects and fonts leave with it
	void Unloaded(const SiffLoadSet* loadSet);
	// the key frames with one of the file's names, or 0
	CKeyFrameEntry* FindKeyFrames(unsigned int hash);
	// whether the object is one of the file's, and in use
	bool Has(unsigned int id, int screen = kScreen_Race);
	// moves the key frames of one of the file's texts sideways, once in each copy of the file (the first frame, which the
	// text's animation leaves out, tells)
	void MoveTextFrames(unsigned int id, float across);
	// how much of its slide a notice with a text this wide makes, by the iOS version's numbers
	// (HUDObject_ScoringMoveText::Update at 0x316714: the bar from -150 to -1524, the text from -308)
	float NoticeSlide(unsigned int pixels);
	// whether it is one that hangs from the screen's side (drawn beside the 16:9 area too)
	bool IsAtSide(unsigned int id);
	// the iOS version's place, which is one text: "2ND", in the player's language
	void WritePlace(char* text, unsigned int size, unsigned int position);
	// what the iOS version says on its introduction where the Windows version says this, with a button's sign in front: the
	// same without that sign where the iOS version has no text of its own (it is not in that language)
	const char* TapText(const char* text);
}
