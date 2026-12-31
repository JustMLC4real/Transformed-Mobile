// The copy of the scene that water, glass and heat read, made only when they do (SlSceneOnePass_BeginCopy).
#pragma once
#include "SlSceneOnePass.h"

namespace OnePass
{
	// At each task: true when it was the copy's or the water's, and is done now.
	bool HandleCopy(SlRenderContext& context, SlSceneManager* scene, SlSceneTask* task);
} // namespace OnePass
