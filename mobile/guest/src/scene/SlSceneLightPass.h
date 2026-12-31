// The light of the scene, drawn in one pass (SlSceneOnePass.cpp tells why).
#pragma once
#include "SlSceneOnePass.h"

namespace OnePass
{
	// The tasks of the window that is being drawn, which the pass stands in for.
	struct Tasks
	{
		SlScenePSSMMaskTask* mask;
		SlSceneDeferredShadingTask* shading;
		SlSceneDeferredGIShadingTask* volumes;
		SlSceneSSAOFogTask* fog;
	};

	// Ways of drawing, for measuring.
	enum Way : char
	{
		kUsual = '0',
		kNoShadow = '1',
		kNoVolumes = '2',
		kNoShadowNorVolumes = '3',
		kNarrowShadow = '4',
		kNothing = '5',
		kBothSplits = '6',   // those pixels that look for themselves do so in both splits
		kFourTogether = '7', // four pixels looking together
		kByItself = 'R',     // every pixel works out the whole filter itself
		kAsSetting = 0       // the next one of SART_LIGHTWAYS, or the usual one
	};

	char TestMode(); // the first letter of SART_ONEPASS, or 0

	// Draws the light of the whole scene. False: it can't be done in this frame, and nothing has been drawn.
	bool DrawLight(SlRenderContext& context, SlSceneManager* scene, const Tasks& tasks, Way way = kAsSetting);
} // namespace OnePass
