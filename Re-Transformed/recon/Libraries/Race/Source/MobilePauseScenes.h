#pragma once
// Not in the original: the screens of the mobile (iOS) version's pause menu, for the Android version. They are not part of
// the game's files: the app makes pause_ios.bin on the device from the player's own copy of the iOS version
// (mobile/host/art/pause_menu.cpp), and it lies in the game's folder. Without the file the game keeps the Windows version's pause menu.
class ITouchMenu;

namespace MobilePauseScenes
{
	// reads the file, once; whether the screens are there
	bool Load();

	// a screen on (at its first key frame) and off
	void Create(unsigned int scene, unsigned int renderList);
	void Kill(unsigned int scene);

	// an object of theirs from one key frame to another
	void Play(unsigned int object, unsigned int from, unsigned int to, bool withChildren);
	// one of cFrontEndScene's sounds
	void PlaySound(int sound);

	// what can be touched: first none, then each with its number, which the listener gets; then on, and at the end off
	void ClearAreas();
	void AddArea(unsigned int object, unsigned int area);
	void StartTouch(ITouchMenu* listener);
	void StopTouch(ITouchMenu* listener);

	// The screens are made in pixels of 1024 x 768.
	// puts an object at a place of its parent, in every key frame
	void Place(unsigned int object, float x, float y);
	// makes the box that a centred text is cut off by this wide, and narrows the text when it is wider than that
	void WidenTextBox(unsigned int text, unsigned int box, float width);

	// where on them a place on the 16:9 area of the display is
	float FromAreaX(float x);
}
