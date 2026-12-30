// Direct3D 9 itself: which graphics chip there is and what it can do, and the way in for the game (host/d3d9/d3d9.cpp).
//
// It takes the place of DXVK, which does the same for any game and any chip of a PC. This does only what this game
// needs, on the chips of phones.
#include "caps9.h"
#include "counted.h"
#include "device9.h"
#include "formats.h"
#include "pass_times.h"
#include "screen.h"
#include "ways.h"
#include "work.h"
#include <android/native_window.h>
#include <cstring>

namespace justvk
{
	void FillCaps(D3DCAPS9& caps)
	{
		const VkPhysicalDeviceLimits& limits = g_chip.properties.limits;
		memset(&caps, 0, sizeof(caps));
		caps.DeviceType = D3DDEVTYPE_HAL;
		caps.Caps2 = D3DCAPS2_FULLSCREENGAMMA | D3DCAPS2_DYNAMICTEXTURES;
		caps.Caps3 = D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD | D3DCAPS3_COPY_TO_VIDMEM | D3DCAPS3_COPY_TO_SYSTEMMEM;
		caps.PresentationIntervals = D3DPRESENT_INTERVAL_ONE | D3DPRESENT_INTERVAL_IMMEDIATE;
		caps.DevCaps = D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_EXECUTEVIDEOMEMORY |
					   D3DDEVCAPS_TLVERTEXSYSTEMMEMORY | D3DDEVCAPS_TLVERTEXVIDEOMEMORY |
					   D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_CANRENDERAFTERFLIP |
					   D3DDEVCAPS_TEXTURENONLOCALVIDMEM | D3DDEVCAPS_DRAWPRIMITIVES2 | D3DDEVCAPS_DRAWPRIMITIVES2EX |
					   D3DDEVCAPS_HWTRANSFORMANDLIGHT | D3DDEVCAPS_CANBLTSYSTONONLOCAL | D3DDEVCAPS_HWRASTERIZATION |
					   D3DDEVCAPS_PUREDEVICE;
		caps.PrimitiveMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW |
								 D3DPMISCCAPS_CULLCCW | D3DPMISCCAPS_COLORWRITEENABLE | D3DPMISCCAPS_CLIPTLVERTS |
								 D3DPMISCCAPS_BLENDOP | D3DPMISCCAPS_INDEPENDENTWRITEMASKS |
								 D3DPMISCCAPS_SEPARATEALPHABLEND | D3DPMISCCAPS_MRTINDEPENDENTBITDEPTHS |
								 D3DPMISCCAPS_MRTPOSTPIXELSHADERBLENDING;
		caps.RasterCaps = D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_MIPMAPLODBIAS | D3DPRASTERCAPS_ANISOTROPY |
						  D3DPRASTERCAPS_COLORPERSPECTIVE | D3DPRASTERCAPS_SCISSORTEST |
						  D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS | D3DPRASTERCAPS_DEPTHBIAS;
		caps.ZCmpCaps = caps.AlphaCmpCaps = D3DPCMPCAPS_NEVER | D3DPCMPCAPS_LESS | D3DPCMPCAPS_EQUAL |
											D3DPCMPCAPS_LESSEQUAL | D3DPCMPCAPS_GREATER | D3DPCMPCAPS_NOTEQUAL |
											D3DPCMPCAPS_GREATEREQUAL | D3DPCMPCAPS_ALWAYS;
		caps.SrcBlendCaps = caps.DestBlendCaps =
			D3DPBLENDCAPS_ZERO | D3DPBLENDCAPS_ONE | D3DPBLENDCAPS_SRCCOLOR | D3DPBLENDCAPS_INVSRCCOLOR |
			D3DPBLENDCAPS_SRCALPHA | D3DPBLENDCAPS_INVSRCALPHA | D3DPBLENDCAPS_DESTALPHA | D3DPBLENDCAPS_INVDESTALPHA |
			D3DPBLENDCAPS_DESTCOLOR | D3DPBLENDCAPS_INVDESTCOLOR | D3DPBLENDCAPS_SRCALPHASAT |
			D3DPBLENDCAPS_BOTHSRCALPHA | D3DPBLENDCAPS_BOTHINVSRCALPHA | D3DPBLENDCAPS_BLENDFACTOR;
		caps.ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB |
						 D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGGOURAUD;
		caps.TextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_PROJECTED |
						   D3DPTEXTURECAPS_CUBEMAP | D3DPTEXTURECAPS_VOLUMEMAP | D3DPTEXTURECAPS_MIPMAP |
						   D3DPTEXTURECAPS_MIPVOLUMEMAP | D3DPTEXTURECAPS_MIPCUBEMAP;
		caps.TextureFilterCaps = caps.CubeTextureFilterCaps = caps.VolumeTextureFilterCaps =
			D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MINFANISOTROPIC |
			D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT |
			D3DPTFILTERCAPS_MAGFLINEAR | D3DPTFILTERCAPS_MAGFANISOTROPIC;
		caps.TextureAddressCaps = caps.VolumeTextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR |
																  D3DPTADDRESSCAPS_CLAMP | D3DPTADDRESSCAPS_BORDER |
																  D3DPTADDRESSCAPS_INDEPENDENTUV;
		caps.LineCaps = D3DLINECAPS_TEXTURE | D3DLINECAPS_ZTEST | D3DLINECAPS_BLEND | D3DLINECAPS_ALPHACMP;
		caps.MaxTextureWidth = caps.MaxTextureHeight = caps.MaxTextureAspectRatio = limits.maxImageDimension2D;
		caps.MaxVolumeExtent = limits.maxImageDimension3D;
		caps.MaxTextureRepeat = 8192;
		caps.MaxAnisotropy = 16;
		caps.MaxVertexW = 1e10f;
		caps.GuardBandLeft = caps.GuardBandTop = -32768;
		caps.GuardBandRight = caps.GuardBandBottom = 32768;
		caps.StencilCaps = D3DSTENCILCAPS_KEEP | D3DSTENCILCAPS_ZERO | D3DSTENCILCAPS_REPLACE | D3DSTENCILCAPS_INCRSAT |
						   D3DSTENCILCAPS_DECRSAT | D3DSTENCILCAPS_INVERT | D3DSTENCILCAPS_INCR | D3DSTENCILCAPS_DECR |
						   D3DSTENCILCAPS_TWOSIDED;
		caps.FVFCaps = 8;
		caps.TextureOpCaps = D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_MODULATE;
		caps.MaxTextureBlendStages = caps.MaxSimultaneousTextures = 8;
		caps.VertexProcessingCaps = D3DVTXPCAPS_DIRECTIONALLIGHTS;
		caps.MaxPointSize = limits.pointSizeRange[1];
		caps.MaxPrimitiveCount = 0x555555;
		caps.MaxVertexIndex = 0xFFFFFF;
		caps.MaxStreams = 16;
		caps.MaxStreamStride = 508;
		caps.VertexShaderVersion = D3DVS_VERSION(3, 0);
		caps.PixelShaderVersion = D3DPS_VERSION(3, 0);
		caps.MaxVertexShaderConst = 256;
		caps.PixelShader1xMaxValue = 3.4e38f;
		caps.DevCaps2 = D3DDEVCAPS2_STREAMOFFSET | D3DDEVCAPS2_CAN_STRETCHRECT_FROM_TEXTURES |
						D3DDEVCAPS2_VERTEXELEMENTSCANSHARESTREAMOFFSET;
		caps.NumberOfAdaptersInGroup = 1;
		caps.DeclTypes = D3DDTCAPS_UBYTE4 | D3DDTCAPS_UBYTE4N | D3DDTCAPS_SHORT2N | D3DDTCAPS_SHORT4N |
						 D3DDTCAPS_USHORT2N | D3DDTCAPS_USHORT4N | D3DDTCAPS_FLOAT16_2 | D3DDTCAPS_FLOAT16_4;
		caps.NumSimultaneousRTs = kColours;
		caps.StretchRectFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR |
									 D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR;
		caps.VS20Caps = {D3DVS20CAPS_PREDICATION, D3DVS20_MAX_DYNAMICFLOWCONTROLDEPTH, D3DVS20_MAX_NUMTEMPS,
			D3DVS20_MAX_STATICFLOWCONTROLDEPTH};
		caps.PS20Caps = {D3DPS20CAPS_ARBITRARYSWIZZLE | D3DPS20CAPS_GRADIENTINSTRUCTIONS | D3DPS20CAPS_PREDICATION |
							 D3DPS20CAPS_NODEPENDENTREADLIMIT | D3DPS20CAPS_NOTEXINSTRUCTIONLIMIT,
			D3DPS20_MAX_DYNAMICFLOWCONTROLDEPTH, D3DPS20_MAX_NUMTEMPS, D3DPS20_MAX_STATICFLOWCONTROLDEPTH,
			D3DPS20_MAX_NUMINSTRUCTIONSLOTS};
		caps.VertexTextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MAGFPOINT;
		caps.MaxVShaderInstructionsExecuted = caps.MaxPShaderInstructionsExecuted = 0xFFFFFFFF;
		caps.MaxVertexShader30InstructionSlots = caps.MaxPixelShader30InstructionSlots = 32768;
	}

	namespace
	{
		constexpr u32 kHertz = 60;

		struct Size
		{
			u32 width, height;
		};

		// What the game gets to choose from. The last is the screen, as far as the game knows: the real one's size
		// comes from the window.
		constexpr Size kModes[] = {{640, 480}, {800, 600}, {960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}};

		class Interface9 final : public Counted<IDirect3D9>
		{
		public:
			HRESULT RegisterSoftwareDevice(void*) override { return Refuse("RegisterSoftwareDevice"); }

			UINT GetAdapterCount() override { return 1; }

			HRESULT GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER9* out) override
			{
				memset(out, 0, sizeof(*out));
				snprintf(out->Description, sizeof(out->Description), "%s", g_chip.properties.deviceName);
				snprintf(out->DeviceName, sizeof(out->DeviceName), "\\\\.\\DISPLAY1"); // as Windows calls the first one
				snprintf(out->Driver, sizeof(out->Driver), "JustVK");
				out->VendorId = g_chip.properties.vendorID;
				out->DeviceId = g_chip.properties.deviceID;
				out->DriverVersion.QuadPart = INT64_MAX;
				return D3D_OK;
			}

			UINT GetAdapterModeCount(UINT, D3DFORMAT format) override
			{
				return format == D3DFMT_X8R8G8B8 ? UINT(std::size(kModes)) : 0;
			}

			HRESULT EnumAdapterModes(UINT, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* out) override
			{
				if (mode >= GetAdapterModeCount(0, format))
				{
					return D3DERR_INVALIDCALL;
				}
				*out = {kModes[mode].width, kModes[mode].height, kHertz, D3DFMT_X8R8G8B8};
				return D3D_OK;
			}

			HRESULT GetAdapterDisplayMode(UINT, D3DDISPLAYMODE* out) override
			{
				return EnumAdapterModes(0, D3DFMT_X8R8G8B8, UINT(std::size(kModes)) - 1, out);
			}

			HRESULT CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, WINBOOL) override { return D3D_OK; }

			HRESULT CheckDeviceFormat(
				UINT, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE type, D3DFORMAT name) override
			{
				Guard guard(g_deviceLock);
				const Format& format = FormatOf(name);
				const bool isTarget = usage & D3DUSAGE_RENDERTARGET, isDepth = usage & D3DUSAGE_DEPTHSTENCIL;
				const bool isSrgb = usage & (D3DUSAGE_QUERY_SRGBREAD | D3DUSAGE_QUERY_SRGBWRITE);
				if (format.name == D3DFMT_UNKNOWN || (isDepth && !format.IsDepth()) ||
					(isSrgb && format.srgb == VK_FORMAT_UNDEFINED) || (isTarget && type == D3DRTYPE_VOLUMETEXTURE))
				{
					return D3DERR_NOTAVAILABLE;
				}
				VkFormatFeatureFlags features = type == D3DRTYPE_SURFACE ? 0 : VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
				features |= isTarget ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT : 0;
				features |= isDepth ? VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT : 0;
				features |= usage & D3DUSAGE_QUERY_FILTER ? VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT : 0;
				features |=
					usage & D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT : 0;
				return CanUse(isSrgb ? format.srgb : format.plain, features) ? D3D_OK : D3DERR_NOTAVAILABLE;
			}

			HRESULT CheckDeviceMultiSampleType(
				UINT, D3DDEVTYPE, D3DFORMAT, WINBOOL, D3DMULTISAMPLE_TYPE samples, DWORD* levels) override
			{
				if (levels)
				{
					*levels = 1;
				}
				return samples == D3DMULTISAMPLE_NONE ? D3D_OK : D3DERR_NOTAVAILABLE;
			}

			HRESULT CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) override
			{
				return D3D_OK;
			}

			HRESULT CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT) override { return D3D_OK; }

			HRESULT GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS9* out) override
			{
				FillCaps(*out);
				return D3D_OK;
			}

			HMONITOR GetAdapterMonitor(UINT) override { return nullptr; }

			HRESULT CreateDevice(UINT, D3DDEVTYPE, HWND window, DWORD, D3DPRESENT_PARAMETERS* parameters,
				IDirect3DDevice9** out) override
			{
				*out = nullptr;
				Guard guard(g_deviceLock);
				if (!OpenDevice())
				{
					return D3DERR_NOTAVAILABLE;
				}
				ANativeWindow* const own = window ? *reinterpret_cast<ANativeWindow**>(window) : nullptr;
				if (!parameters->BackBufferWidth || !parameters->BackBufferHeight)
				{
					const Size screen = kModes[std::size(kModes) - 1];
					parameters->BackBufferWidth = own ? UINT(ANativeWindow_getWidth(own)) : screen.width;
					parameters->BackBufferHeight = own ? UINT(ANativeWindow_getHeight(own)) : screen.height;
				}
				parameters->BackBufferCount = std::max(parameters->BackBufferCount, 1u);
				return Give(new Device9(this, window, *parameters), out);
			}
		};

		PFN_vkGetInstanceProcAddr s_playersDriver;
	} // namespace
} // namespace justvk

// ---- the way in: the same as our DXVK has it

#define EXPORT extern "C" __attribute__((visibility("default")))

EXPORT void SasrtUseVulkan(void* driver)
{
	justvk::s_playersDriver = reinterpret_cast<PFN_vkGetInstanceProcAddr>(driver);
}

EXPORT IDirect3D9* Direct3DCreate9(UINT)
{
	if (!justvk::OpenDriver(justvk::s_playersDriver))
	{
		return nullptr;
	}
	IDirect3D9* direct3D = nullptr;
	justvk::Give(new justvk::Interface9, &direct3D);
	return direct3D;
}

// Microseconds that the graphics chip had nothing to do, since the beginning.
EXPORT u64 SasrtGpuIdle()
{
	return justvk::g_work.IdleTime();
}

EXPORT u32 SasrtFramesShown()
{
	return justvk::g_work.FramesShown();
}

EXPORT void SasrtShowEvery(u32 milliseconds)
{
	justvk::g_showEvery = milliseconds;
}

// How long each step takes, the mean of so many frames, to the log. With 0: whether that is still going on.
EXPORT u32 SasrtMeasurePasses(u32 frames)
{
	return justvk::pass_times::Measure(frames);
}

EXPORT u32 SasrtBlendsTwo()
{
	return u32(justvk::GetBlendsTwo());
}

EXPORT u32 SasrtHangsOnMarks()
{
	return justvk::g_ways.stencilMarks;
}
