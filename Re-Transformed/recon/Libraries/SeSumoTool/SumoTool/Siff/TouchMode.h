#pragma once
// Not in the original: whether the Android version has the race screen, the touch buttons and the pause menu of the mobile
// (iOS) version, or those of the Windows version (SART_TOUCHMODE=windows, a choice on the app's start screen).
#include <stdlib.h>
#include <string.h>

namespace TouchMode
{
	inline bool IsMobile()
	{
#ifdef SASRT_MOBILE
		static const char* const s_mode = getenv("SART_TOUCHMODE");
		static const bool s_mobile = s_mode == 0 || strcmp(s_mode, "windows") != 0;
		return s_mobile;
#else
		return false;
#endif
	}
}
