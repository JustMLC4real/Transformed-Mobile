#pragma once
#include "cFrontEndScene.h"
#include "Libraries/Race/Source/MobileOptions.h"

// Not in the original: the main menu's options as in the mobile (iOS) version, for the Android version.
class cOptionsMobile : public cFrontEndScene
{
public:
	// The options for how the game is played now: these with touch or tilt controls in the mobile mode (TouchMode.h),
	// otherwise the Windows version's (cOptions), which a game pad can use.
	static void AddOptionsScene();

#ifdef SASRT_MOBILE
	cOptionsMobile() : m_exit(MobileOptions::Exit_None) {}

	virtual void PreUpdate() override;
	virtual void Update() override;
	virtual void PostUpdate() override;
	virtual void ClearData() override;
	virtual void Finish() override;

private:
	MobileOptions::Exit m_exit;
#endif
};
