// Not in the original: the look that a mod gives the picture (guest/src/scene/SlSceneLook.cpp).
#pragma once
#include "SlSceneManager/Common/SlResPtr.h"
#include "SlRender/Common/SlTexture.h"

class SlRenderContext;

// Changes the finished picture of a view, before its edges are smoothed and the display is drawn over it. Nothing
// without such a mod. (SlSceneTonalBloomColourGradingTask.cpp)
void SlSceneLook_Draw(SlRenderContext& context, const SlResPtr<SlTexture>& picture);

// The device is lost, or the pictures get another size.
void SlSceneLook_ReleaseTargets();
