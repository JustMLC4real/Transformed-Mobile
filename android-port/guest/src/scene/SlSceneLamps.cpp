// The lamps of a scene without the original's marks in the stencil (SlSceneDeferredShadingTask.cpp).
//
// The original draws the shape of each lamp's reach twice: first it marks where the picture lies in front of it, and
// then it lights what isn't marked. While it writes those marks, the program reads the depth out of the same picture.
// An Adreno 619 hung there, at the first lamps of the menu's islands, on every way of drawing. The marks hardly matter:
// a lamp's program gives a pixel out of its reach nothing. Only along the edges of the shape, which has flat faces
// where the reach is round, one pixel in two thousand differs (dev/parity.py, SASRT_NOMARKS=1).
#include "SlSceneShortcuts.h"

extern "C" int h_HangsOnMarks(); // host/d3d9/d3d9.cpp

bool SlSceneLamps_AreUnmarked()
{
	static const bool s_hangs = h_HangsOnMarks() != 0;
	return s_hangs && SlSceneShortcut::IsTaken(SlSceneShortcut::kLampsUnmarked);
}
