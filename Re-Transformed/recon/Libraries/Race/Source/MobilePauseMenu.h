#pragma once
// Not in the original: the pause menu of the mobile (iOS) version, for the Android version: four round buttons, and options
// with pages for the sound and the two ways of steering, each of these with its settings. PauseHandler stops and resumes
// the race as for its own menus; this shows the screens (MobilePauseScenes.h) and acts on touches.
class PauseHandler;

namespace MobilePauseMenu
{
#ifdef SASRT_MOBILE
	// whether a racer's pause gets this menu: with touch or tilt controls in the mobile mode (TouchMode.h); a game pad has
	// the Windows version's menu
	bool IsWanted(int racerIndex);

	// reads its screens, so that the race need not wait for them at the first pause
	void Prepare();

	void Open(PauseHandler* handler);
	bool IsOpen();
	void Update();

	// off at once
	void Close();
#else
	inline bool IsWanted(int) { return false; }
	inline void Prepare() {}
	inline void Open(PauseHandler*) {}
	inline bool IsOpen() { return false; }
	inline void Update() {}
	inline void Close() {}
#endif
}
