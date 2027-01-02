// Not in the original: the light of the scene drawn in one pass over the screen.
//
// The phone's graphics chip pays for every pass over the screen by fetching and storing all of it. The original lights
// the scene in four of them (the shadow mask by splits, the sun, the ambient light volumes, the occlusion and fog into
// another target), each reading the same few textures again. This draws the same sums in one quad: the point and spot
// lights first, then the rest over them, what is there already scaled by the (coloured) occlusion and fog through the
// blending. A task that it can't do it for draws itself as always.
//
// The game calls the functions here (SlSceneOnePass.h). The work is in SlSceneLightPass.cpp, with the programs of
// SlSceneLightPrograms.cpp; SlSceneLazyCopy.cpp saves another pass in the same way.
//
// Environment variables, for testing and measuring:
//   SART_ONEPASS       0: off, everything as in the original
//                      2: every 60th frame lit both ways, saved as save/lit<n>_one.raw and _apart.raw
//                      3: what neither this nor the sky covers, in purple
//                      5: every 300th frame lit in several ways, saved as save/lit<n>_<way>.raw
//   SART_LIGHTWAYS     a row of ways (enum Way): each frame takes the next
//   SART_SHADOWSHARED  how a wide shadow is filtered (enum class ShadowFilter)
//   SART_HALFLIMITS    <a>,<b>: when a pixel doesn't take the half size shadow (kHalfMove)
//   SART_COPYSCENE     1: the scene is copied in every frame
#include "SlSceneOnePass.h"
#include "SlSceneLazyCopy.h"
#include "SlSceneLightPass.h"
#include "SlSceneManager/Common/SlScenePSSMMaskTask.h"
#include "SlSceneManager/Common/SlSceneDeferredShadingTask.h"
#include "SlSceneManager/Common/SlSceneSSAOTask.h"
#include "SlSceneManager/Common/SlSceneSSAOFogTask.h"
#include "SlGI/Common/SlGIDeferredShadingTask.h"
#include "SlRender/Common/SlTexture.h"
#include "SlRender/PcDx9/SlTexture_Platform.h"
#include "SlRender/PcDx9/SlRenderContext.h"
#include <d3d9.h>
#include <stdio.h>

extern "C" unsigned int h_BlendsTwo(); // host/d3d9/d3d9.cpp

namespace
{
	OnePass::Tasks s_tasks;
	bool s_isLit; // the light of this window has been drawn: its other tasks have nothing left to do

	// ---- saving the lit scene, for testing: two numbers, its width and height, then the pixels: blue, green, red,
	// alpha

	template <class Object>
	struct Released // lets go of a Direct3D object at the end
	{
		Object* object = 0;

		~Released()
		{
			if (object != 0)
			{
				object->Release();
			}
		}
	};

	void WritePicture(const char* path, IDirect3DSurface9* picture, unsigned int width, unsigned int height)
	{
		D3DLOCKED_RECT lock;
		if (picture->LockRect(&lock, 0, D3DLOCK_READONLY) != D3D_OK)
		{
			return;
		}
		FILE* const file = fopen(path, "wb");
		if (file != 0)
		{
			const unsigned int size[2] = {width, height};
			fwrite(size, sizeof(size), 1, file);
			for (unsigned int y = 0; y < height; ++y)
			{
				fwrite(static_cast<const char*>(lock.pBits) + y * lock.Pitch, width * 4, 1, file);
			}
			fclose(file);
		}
		picture->UnlockRect();
	}

	void Save(SlRenderContext& context, int number, const char* name)
	{
		IDirect3DDevice9* const device = context.m_pDevice;
		IDirect3DTexture9* const texture =
			static_cast<IDirect3DTexture9*>(s_tasks.fog->m_ssaoTask->m_output->m_platform.m_pTexture);
		Released<IDirect3DSurface9> from, converted, readable;
		D3DSURFACE_DESC size;
		if (texture->GetSurfaceLevel(0, &from.object) != D3D_OK || from.object->GetDesc(&size) != D3D_OK ||
			device->CreateRenderTarget(size.Width, size.Height, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE,
				&converted.object, 0) != D3D_OK ||
			device->CreateOffscreenPlainSurface(
				size.Width, size.Height, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &readable.object, 0) != D3D_OK)
		{
			return;
		}
		device->StretchRect(from.object, 0, converted.object, 0, D3DTEXF_POINT);
		device->GetRenderTargetData(converted.object, readable.object);
		char path[80];
		snprintf(path, sizeof(path), "save/lit%d_%s.raw", number, name);
		WritePicture(path, readable.object, size.Width, size.Height);
	}

	// SART_ONEPASS=5. The first way is the standard to compare the others with.
	void SaveEveryWay(SlRenderContext& context, SlSceneManager* scene)
	{
		static int s_frame = 0;
		if (++s_frame % 300 != 0)
		{
			return;
		}
		for (const OnePass::Way way :
			{OnePass::kByItself, OnePass::kBothSplits, OnePass::kFourTogether, OnePass::kUsual})
		{
			if (OnePass::DrawLight(context, scene, s_tasks, way))
			{
				const char name[] = {way, 0};
				Save(context, s_frame / 300, name);
			}
		}
	}

	// SART_ONEPASS=2: the number of the frame that is lit both ways now, or 0.
	int s_comparison;

	// Saves the light as it was drawn in one pass, in every 60th frame; the tasks then draw it apart as well.
	void BeginComparison(SlRenderContext& context)
	{
		static int s_frame = 0;
		s_comparison = s_isLit && ++s_frame % 60 == 0 ? s_frame / 60 : 0;
		if (s_comparison != 0)
		{
			Save(context, s_comparison, "one");
			s_isLit = false;
		}
	}

	void EndComparison(SlRenderContext& context, SlSceneManager* scene)
	{
		s_tasks.fog->Process(context, scene);
		Save(context, s_comparison, "apart");
		s_comparison = 0;
	}
} // namespace

void SlSceneOnePass_Begin(SlScenePSSMMaskTask* mask, SlSceneDeferredShadingTask* shading,
	SlSceneDeferredGIShadingTask* volumes, SlSceneSSAOFogTask* fog)
{
	s_tasks = {mask, shading, volumes, fog};
	s_isLit = false;
}

SlSceneTask* g_SlScene_pCover;

bool SlSceneOnePass_Handle(SlRenderContext& context, SlSceneManager* scene, SlSceneTask* task)
{
	if (OnePass::HandleCopy(context, scene, task))
	{
		return true;
	}
	if (s_tasks.mask == 0 || s_tasks.shading == 0 || s_tasks.volumes == 0 || s_tasks.fog == 0)
	{
		return false;
	}
	if (task == s_tasks.mask) // the first of the four
	{
		if (OnePass::TestMode() == '5')
		{
			SaveEveryWay(context, scene);
		}
		// Until it is known whether the graphics chip takes the program (h_BlendsTwo: 2), the tasks draw the light as
		// well, over this. A chip that refuses it then doesn't show a frame without light.
		const bool isKnown = h_BlendsTwo() != 2;
		s_isLit = OnePass::DrawLight(context, scene, s_tasks) && isKnown;
		if (OnePass::TestMode() == '2')
		{
			BeginComparison(context);
		}
	}
	else if (task == s_tasks.fog && s_comparison != 0) // the last
	{
		EndComparison(context, scene);
		return true;
	}
	return s_isLit &&
		   (task == s_tasks.mask || task == s_tasks.shading || task == s_tasks.volumes || task == s_tasks.fog);
}
