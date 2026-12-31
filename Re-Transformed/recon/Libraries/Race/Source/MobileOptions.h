#pragma once
// Not in the original: the options of the mobile (iOS) version, for the Android version: pages for the sound and the two ways
// of steering, each of these with its settings, and a row of tiles below them. The pause menu (MobilePauseMenu.h) and the
// main menu (cOptionsMobile.h) open them. The screens are in MobilePauseScenes.h.
class User;

namespace MobileOptions
{
#ifdef SASRT_MOBILE
	enum Exit
	{
		Exit_None, // still open
		Exit_Back,
		Exit_Credits // (its tile is not there in the pause)
	};

	// For the user whose options they are. MobilePauseScenes::Load has to have found the screens.
	void Open(User* user, unsigned int renderList, bool inPause);
	// back: whether the device's back key is pressed. Says where to go once the pages have slid off.
	Exit Update(bool back);
	// whether they are sliding off
	bool IsLeaving();
	// off at once
	void Close();
#endif
}
