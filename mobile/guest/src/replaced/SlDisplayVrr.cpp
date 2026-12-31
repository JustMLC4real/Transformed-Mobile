// Replaces the game's SlDisplayVrr.cpp, the limit on the frames a second for a PC screen that follows the game's own
// rate: it does nothing here.
#include "SlRender/PcDx9/SlDisplayVrr.h"

double SlDisplayVrr_FramePeriod(HWND__*)
{
	return 0.0;
}

void SlDisplayVrr_FrameBuilt(__int64) {}
