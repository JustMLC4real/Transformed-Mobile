// The original copies the lit scene in every frame, for the water to read. Only water, glass and heat do read it. In a
// frame without them the two pictures change places instead, and the water's part of the frame is drawn on in the same
// pass. The frame before says which it will be; when something reads the copy after all it is made right there
// (third_party/dxvk, d3d9_device.cpp, PrepareDraw).
//
// Environment variable, for testing: SART_COPYSCENE=1 copies the scene in every frame.
#include "SlSceneLazyCopy.h"
#include "SlSceneShortcuts.h"
#include "SlSceneManager/Common/SlSceneCopyRenderTargetTask.h"
#include "SlRender/Common/SlTexture.h"
#include "SlRender/PcDx9/SlTexture_Platform.h"
#include "SlRender/PcDx9/SlRenderContext.h"
#include <d3d9.h>
#include <stdlib.h>

namespace
{
	// ---- values of D3DSAMP_MIPMAPLODBIAS that are orders to the port's Direct3D 9, about the picture in this stage

	const DWORD kSceneStage = 6;
	const DWORD kWatchScene = MAKEFOURCC('S', 'C', 'N', 'W');        // say from here on whether it is read
	const DWORD kCopySceneWhenRead = MAKEFOURCC('S', 'C', 'N', 'L'); // make it when something reads it
	const DWORD kWasSceneRead = MAKEFOURCC('S', 'C', 'N', 'E');      // was it read? (S_FALSE: yes)

	const int kEngineStages = 8;

	SlSceneTask* s_copyTask;
	SlSceneTask* s_waterTask;
	SlTexture* s_from;
	SlTexture* s_to;
	bool s_isNeeded = true; // whether something read the copy, in the last frames

	HRESULT Order(SlRenderContext& context, DWORD order)
	{
		return context.m_pDevice->SetSamplerState(kSceneStage, D3DSAMP_MIPMAPLODBIAS, order);
	}

	bool AreAlike()
	{
		return s_from->m_width == s_to->m_width && s_from->m_height == s_to->m_height &&
			   s_from->m_format == s_to->m_format && s_from->m_platform.m_pTexture != 0 &&
			   s_to->m_platform.m_pTexture != 0;
	}

	void ChangePlaces(SlRenderContext& context)
	{
		SlTexture_Platform& from = s_from->m_platform;
		SlTexture_Platform& to = s_to->m_platform;
		IDirect3DBaseTexture9* const texture = from.m_pTexture;
		IDirect3DSurface9* const surface = from.m_pSurface;
		from.m_pTexture = to.m_pTexture;
		from.m_pSurface = to.m_pSurface;
		to.m_pTexture = texture;
		to.m_pSurface = surface;
		for (int stage = 0; stage < kEngineStages; ++stage)
		{
			if (context.m_stageTextures[stage] == s_from || context.m_stageTextures[stage] == s_to)
			{
				context.m_stageTextures[stage] = 0;
				context.m_pDevice->SetTexture(stage, 0);
			}
		}
	}

	void DoCopy(SlRenderContext& context, SlSceneManager* scene)
	{
		if (s_isNeeded || !AreAlike())
		{
			s_copyTask->Process(context, scene);
			Order(context, kWatchScene); // (after it: it reads the picture itself)
		}
		else
		{
			Order(context, kCopySceneWhenRead);
			ChangePlaces(context);
		}
	}

	void DoWater(SlRenderContext& context, SlSceneManager* scene)
	{
		s_waterTask->Process(context, scene);
		const bool isRead = Order(context, kWasSceneRead) == S_FALSE;
		static int s_told = 0;
		if (isRead && !s_isNeeded && s_told < 40)
		{
			++s_told;
			OutputDebugStringA("the copy of the scene: read again\n");
		}
		// (not back at once: a pool or a fire at the edge of the picture comes and goes)
		static int s_framesUnread = 0;
		s_framesUnread = isRead ? 0 : s_framesUnread + 1;
		s_isNeeded = isRead || (s_isNeeded && s_framesUnread < 30);
	}
} // namespace

void SlSceneOnePass_BeginCopy(SlSceneCopyRenderTargetTask* copy, SlSceneTask* water, SlTexture* from, SlTexture* to)
{
	s_copyTask = copy;
	s_waterTask = water;
	s_from = from;
	s_to = to;
	// The copy has the water's depth target, which it doesn't use, so that the two are one pass
	// (SeWindow_Tasks_Create.cpp).
	if (copy != 0 && water != 0)
	{
		const bool isJoined = SlSceneShortcut::IsTaken(SlSceneShortcut::kPassesJoined);
		copy->m_renderTarget.m_depth = isJoined ? water->m_renderTarget.m_depth : SlResPtr<SlTexture>();
	}
}

bool OnePass::HandleCopy(SlRenderContext& context, SlSceneManager* scene, SlSceneTask* task)
{
	static const char* const s_env = getenv("SART_COPYSCENE");
	static const bool s_isAlwaysCopied = s_env != 0 && s_env[0] == '1';
	const bool isLazy = !s_isAlwaysCopied && SlSceneShortcut::IsTaken(SlSceneShortcut::kSceneCopiedWhenRead);
	if (!isLazy || s_from == 0 || s_to == 0 || (task != s_copyTask && task != s_waterTask))
	{
		return false;
	}
	if (task == s_copyTask)
	{
		DoCopy(context, scene);
	}
	else
	{
		DoWater(context, scene);
	}
	return true;
}
