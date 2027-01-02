// Making the device, and showing a frame. In Direct3D's structures the game has the number that stands for its window,
// and DXVK the window itself.
#include "methods.h"
#include "objects.h"
#include "stats.h"
#include "run.h"
#include "online/calls.h"
#include "sound/game_sound.h"
#include "scene_scale.h"
#include "small_pictures.h"

namespace d3d9
{
	namespace
	{
		// The app has no full screen of its own to ask for: to DXVK it is always a window.
		D3DPRESENT_PARAMETERS FromGame(const D3DPRESENT_PARAMETERS& game)
		{
			D3DPRESENT_PARAMETERS parameters = game;
			parameters.hDeviceWindow = Window(Handle(game.hDeviceWindow));
			parameters.Windowed = TRUE;
			parameters.FullScreen_RefreshRateInHz = 0;
			return parameters;
		}

		// Tells the game what DXVK made of it. What it said itself about its window stays.
		void ToGame(D3DPRESENT_PARAMETERS parameters, D3DPRESENT_PARAMETERS& game)
		{
			parameters.hDeviceWindow = game.hDeviceWindow;
			parameters.Windowed = game.Windowed;
			parameters.FullScreen_RefreshRateInHz = game.FullScreen_RefreshRateInHz;
			game = parameters;
		}

		i32 AfterPresent(HRESULT result)
		{
			HostFrameShown();
			MovieFrameShown();
			StepSceneScale();
			return i32(result);
		}
	} // namespace

	i32 Interface9_CreateDevice(
		Object* self, u32 adapter, u32 type, Handle window, u32 flags, D3DPRESENT_PARAMETERS* parameters, Object** out)
	{
		D3DPRESENT_PARAMETERS own = FromGame(*parameters);
		IDirect3DDevice9* device = nullptr;
		const HRESULT result = Host<IDirect3D9>(self)->CreateDevice(adapter, D3DDEVTYPE(type), Window(window),
			flags | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE, &own, &device);
		Log("Direct3D device %ux%u format %u: %08x", own.BackBufferWidth, own.BackBufferHeight,
			unsigned(own.BackBufferFormat), unsigned(result));
		ToGame(own, *parameters);
		*out = Wrap(device, true);
		return i32(result);
	}

	i32 Device9_Reset(Object* self, D3DPRESENT_PARAMETERS* parameters)
	{
		D3DPRESENT_PARAMETERS own = FromGame(*parameters);
		ForgetSmallPictures();
		const HRESULT result = Host<IDirect3DDevice9>(self)->Reset(&own);
		Log("Direct3D reset %ux%u: %08x", own.BackBufferWidth, own.BackBufferHeight, unsigned(result));
		ToGame(own, *parameters);
		return i32(result);
	}

	i32 Device9_CreateAdditionalSwapChain(Object* self, D3DPRESENT_PARAMETERS* parameters, Object** out)
	{
		D3DPRESENT_PARAMETERS own = FromGame(*parameters);
		IDirect3DSwapChain9* swapChain = nullptr;
		const HRESULT result = Host<IDirect3DDevice9>(self)->CreateAdditionalSwapChain(&own, &swapChain);
		ToGame(own, *parameters);
		*out = Wrap(swapChain, true);
		return i32(result);
	}

	i32 Device9_GetCreationParameters(Object* self, D3DDEVICE_CREATION_PARAMETERS* out)
	{
		const HRESULT result = Host<IDirect3DDevice9>(self)->GetCreationParameters(out);
		out->hFocusWindow = HWND(kWindowHandle);
		return i32(result);
	}

	i32 SwapChain9_GetPresentParameters(Object* self, D3DPRESENT_PARAMETERS* parameters)
	{
		const HRESULT result = Host<IDirect3DSwapChain9>(self)->GetPresentParameters(parameters);
		parameters->hDeviceWindow = HWND(kWindowHandle);
		parameters->Windowed = TRUE;
		parameters->FullScreen_RefreshRateInHz = 0;
		return i32(result);
	}

	// The others in an online race have to know that this player is away.
	void WaitForApp()
	{
		SetOnlineAway(true);
		HostFrameWait();
		SetOnlineAway(false);
	}

	i32 Device9_Present(Object* self, const RECT* from, const RECT* to, Handle, const RGNDATA*)
	{
		static Stat stat("Present");
		Timer timer(stat);
		WaitForApp();
		IDirect3DDevice9* const device = Host<IDirect3DDevice9>(self);
		IDirect3DSurface9* frame = nullptr;
		if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &frame)))
		{
			TakeSmallPicture(device, frame);
			frame->Release();
		}
		return AfterPresent(device->Present(from, to, nullptr, nullptr));
	}

	i32 SwapChain9_Present(Object* self, const RECT* from, const RECT* to, Handle, const RGNDATA*, u32 flags)
	{
		WaitForApp();
		IDirect3DSwapChain9* const swapChain = Host<IDirect3DSwapChain9>(self);
		IDirect3DDevice9* device = nullptr;
		IDirect3DSurface9* frame = nullptr;
		if (SUCCEEDED(swapChain->GetDevice(&device)))
		{
			if (SUCCEEDED(swapChain->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &frame)))
			{
				TakeSmallPicture(device, frame);
				frame->Release();
			}
			device->Release();
		}
		return AfterPresent(swapChain->Present(from, to, nullptr, nullptr, flags));
	}
} // namespace d3d9
