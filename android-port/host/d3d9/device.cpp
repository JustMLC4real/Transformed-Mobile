// Making the device, and showing a frame. Direct3D's structures with a window in them look different to the game, whose
// window is a number of 32 bits.
#include "methods.h"
#include "objects.h"
#include "stats.h"
#include "run.h"
#include "scene_scale.h"
#include "small_pictures.h"

namespace d3d9
{
	struct PresentParameters
	{
		u32 width, height, format, bufferCount, sampleType, sampleQuality, swapEffect; // the same as Direct3D's
		u32 window;
		u32 isWindowed;
		u32 hasDepthBuffer, depthFormat;
		u32 flags, refreshRate, interval;
	};

	namespace
	{
		const size_t kSameBytes = offsetof(PresentParameters, window);

		// The app has no full screen of its own to ask for: to DXVK it is always a window.
		D3DPRESENT_PARAMETERS FromGame(const PresentParameters& game)
		{
			D3DPRESENT_PARAMETERS parameters = {};
			memcpy(&parameters, &game, kSameBytes);
			parameters.hDeviceWindow = Window(game.window);
			parameters.Windowed = TRUE;
			parameters.EnableAutoDepthStencil = game.hasDepthBuffer;
			parameters.AutoDepthStencilFormat = D3DFORMAT(game.depthFormat);
			parameters.Flags = game.flags;
			parameters.FullScreen_RefreshRateInHz = 0;
			parameters.PresentationInterval = game.interval;
			return parameters;
		}

		// Tells the game what DXVK made of it. What it said itself about its window stays.
		void ToGame(const D3DPRESENT_PARAMETERS& parameters, PresentParameters& game)
		{
			memcpy(&game, &parameters, kSameBytes);
			game.hasDepthBuffer = parameters.EnableAutoDepthStencil;
			game.depthFormat = parameters.AutoDepthStencilFormat;
			game.flags = parameters.Flags;
			game.interval = parameters.PresentationInterval;
		}

		i32 AfterPresent(HRESULT result)
		{
			HostFrameShown();
			StepSceneScale();
			return i32(result);
		}
	} // namespace

	i32 Interface9_CreateDevice(
		u32 self, u32 adapter, u32 type, u32 window, u32 flags, PresentParameters* parameters, u32* out)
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

	i32 Device9_Reset(u32 self, PresentParameters* parameters)
	{
		D3DPRESENT_PARAMETERS own = FromGame(*parameters);
		ForgetSmallPictures();
		const HRESULT result = Host<IDirect3DDevice9>(self)->Reset(&own);
		Log("Direct3D reset %ux%u: %08x", own.BackBufferWidth, own.BackBufferHeight, unsigned(result));
		ToGame(own, *parameters);
		return i32(result);
	}

	i32 Device9_CreateAdditionalSwapChain(u32 self, PresentParameters* parameters, u32* out)
	{
		D3DPRESENT_PARAMETERS own = FromGame(*parameters);
		IDirect3DSwapChain9* swapChain = nullptr;
		const HRESULT result = Host<IDirect3DDevice9>(self)->CreateAdditionalSwapChain(&own, &swapChain);
		ToGame(own, *parameters);
		*out = Wrap(swapChain, true);
		return i32(result);
	}

	i32 Device9_GetCreationParameters(u32 self, u32* out)
	{
		D3DDEVICE_CREATION_PARAMETERS parameters;
		const HRESULT result = Host<IDirect3DDevice9>(self)->GetCreationParameters(&parameters);
		out[0] = parameters.AdapterOrdinal;
		out[1] = parameters.DeviceType;
		out[2] = kWindowHandle;
		out[3] = parameters.BehaviorFlags;
		return i32(result);
	}

	i32 SwapChain9_GetPresentParameters(u32 self, PresentParameters* parameters)
	{
		D3DPRESENT_PARAMETERS own;
		parameters->window = kWindowHandle;
		parameters->isWindowed = 1;
		parameters->refreshRate = 0;
		const HRESULT result = Host<IDirect3DSwapChain9>(self)->GetPresentParameters(&own);
		ToGame(own, *parameters);
		return i32(result);
	}

	i32 Device9_Present(u32 self, const RECT* from, const RECT* to, u32, u32)
	{
		static Stat stat("Present");
		Timer timer(stat);
		HostFrameWait();
		IDirect3DDevice9* const device = Host<IDirect3DDevice9>(self);
		IDirect3DSurface9* frame = nullptr;
		if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &frame)))
		{
			TakeSmallPicture(device, frame);
			frame->Release();
		}
		return AfterPresent(device->Present(from, to, nullptr, nullptr));
	}

	i32 SwapChain9_Present(u32 self, const RECT* from, const RECT* to, u32, u32, u32 flags)
	{
		HostFrameWait();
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
