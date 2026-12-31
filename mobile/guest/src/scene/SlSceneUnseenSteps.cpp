// The scene without the steps that draw nothing to see, for a graphics chip that hangs on them.
//
// Over the lit scene the original does two things that write only stencil or depth, in the picture whose depth the
// programs around it read:
// - The shape of each lamp's reach is drawn twice: first it marks where the picture lies in front of it, and then it
//   lights what isn't marked (SlSceneDeferredShadingTask.cpp). The marks hardly matter: a lamp's program gives a pixel
//   out of its reach nothing. Only along the edges of the shape, which has flat faces where the reach is round, one
//   pixel in two thousand differs.
// - Water that has been drawn is drawn again into the depth (WaterNodes.cpp), for what is seen through later: without
//   it a splash or a glow behind a wave shows.
// A player's Adreno 619 hung at the first lamps of the menu's islands, on every way of drawing, and without the marks
// at the first water of a race; tracks without water ran well. dev/android/parity.py with SASRT_NOMARKS=1 shows the difference.
#include "SlSceneShortcuts.h"

extern "C" int h_HangsOnMarks(); // host/d3d9/d3d9.cpp

bool SlScene_SkipsUnseenSteps()
{
	static const bool s_hangs = h_HangsOnMarks() != 0;
	return s_hangs && SlSceneShortcut::IsTaken(SlSceneShortcut::kUnseenStepsSkipped);
}
