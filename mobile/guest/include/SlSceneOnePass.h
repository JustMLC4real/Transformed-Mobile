// Not in the original: the shadow mask, the sun, the ambient volumes, the occlusion and the fog drawn as one quad
// instead of each as its own pass over the whole screen, and the copy of the scene for the water left out where it can
// be. How and why is in guest/src/scene/SlSceneOnePass.cpp.
#pragma once

class SlRenderContext;
class SlSceneManager;
class SlSceneTask;
class SlScenePSSMMaskTask;
class SlScenePSSMTask;
class SlSceneDeferredShadingTask;
class SlSceneDeferredGIShadingTask;
class SlSceneSSAOFogTask;
class SlSceneCopyRenderTargetTask;
class SlTexture;

// The four tasks of the window about to be drawn; 0: none, as for a window without light.
// (SeWindow_Tasks_RenderMain.cpp)
void SlSceneOnePass_Begin(
	SlScenePSSMMaskTask*, SlSceneDeferredShadingTask*, SlSceneDeferredGIShadingTask*, SlSceneSSAOFogTask*);

// ... and the two that follow: the lit scene copied to another picture, for the water to read while it is drawn in that
// other one.
void SlSceneOnePass_BeginCopy(SlSceneCopyRenderTargetTask*, SlSceneTask* water, SlTexture* from, SlTexture* to);

// At each task of the list: true when it is done already. The first of the four draws them all, if it can.
// (SlSceneTaskList.cpp)
bool SlSceneOnePass_Handle(SlRenderContext&, SlSceneManager*, SlSceneTask*);

// The task that draws over the whole picture while it is on (a movie's), or 0. What its list has before it isn't done then:
// nobody would see it, and a phone's chip was so busy with it that the movie skipped pictures.
extern SlSceneTask* g_SlScene_pCover;

// Whether the light gives things a shine (the setting for the light, SART_LIGHTLEVEL; PcGameSettings.cpp).
void SlSceneOnePass_SetShine(bool hasShine);

// What the light step asks of the game: the radius about a shadow split's centre within which the split is drawn
// unblended, as Re-Transformed's shadow mask works it out (SlScenePSSMMaskTask.cpp).
float SlSceneOnePass_UnblendedRadius(const SlScenePSSMTask&, unsigned int split, float fade);
