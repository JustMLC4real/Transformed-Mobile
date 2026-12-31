#include "formats.h"
#include <cstdlib>

namespace d3d9
{
	DxtStorage g_dxtStorage;

	void ChooseDxtStorage(IDirect3D9* direct3D)
	{
		const auto isKnown = [direct3D](D3DFORMAT format)
		{
			return SUCCEEDED(
				direct3D->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, format));
		};
		// with ASTC alone DXVK says that it knows DXT5, but not DXT1
		if (getenv("SASRT_UNPACK") || !isKnown(D3DFMT_DXT5))
		{
			g_dxtStorage = DxtStorage::kUnpacked;
			Log("DXT pictures: unpacked");
		}
		else if (!isKnown(D3DFMT_DXT1))
		{
			g_dxtStorage = DxtStorage::kAstc;
			Log("DXT pictures: as ASTC");
		}
		else
		{
			g_dxtStorage = DxtStorage::kAsItIs;
			Log("DXT pictures: as they are");
		}
	}

	bool IsDxt(D3DFORMAT format)
	{
		switch (format)
		{
		case D3DFMT_DXT1:
		case D3DFMT_DXT2:
		case D3DFMT_DXT3:
		case D3DFMT_DXT4:
		case D3DFMT_DXT5:
			return true;
		default:
			return false;
		}
	}

	dxt::Kind DxtKindOf(D3DFORMAT format)
	{
		switch (format)
		{
		case D3DFMT_DXT1:
			return dxt::Kind::kDxt1;
		case D3DFMT_DXT2:
		case D3DFMT_DXT3:
			return dxt::Kind::kDxt3;
		default:
			return dxt::Kind::kDxt5;
		}
	}

	D3DFORMAT StoredFormat(D3DFORMAT format)
	{
		if (!IsConverted(format))
		{
			return format;
		}
		return g_dxtStorage == DxtStorage::kUnpacked ? D3DFMT_A8R8G8B8 : D3DFMT_DXT5;
	}

	bool IsConverted(D3DFORMAT format)
	{
		return g_dxtStorage != DxtStorage::kAsItIs && IsDxt(format);
	}

	Block BlockOf(D3DFORMAT format)
	{
		switch (u32(format))
		{
		case D3DFMT_DXT1:
		case MAKEFOURCC('A', 'T', 'I', '1'):
			return {4, 4, 8};
		case D3DFMT_DXT2:
		case D3DFMT_DXT3:
		case D3DFMT_DXT4:
		case D3DFMT_DXT5:
		case MAKEFOURCC('A', 'T', 'I', '2'):
			return {4, 4, 16};
		case D3DFMT_A8:
		case D3DFMT_L8:
		case D3DFMT_P8:
		case D3DFMT_A4L4:
		case D3DFMT_R3G3B2:
			return {1, 1, 1};
		case D3DFMT_R5G6B5:
		case D3DFMT_X1R5G5B5:
		case D3DFMT_A1R5G5B5:
		case D3DFMT_A4R4G4B4:
		case D3DFMT_X4R4G4B4:
		case D3DFMT_A8R3G3B2:
		case D3DFMT_A8L8:
		case D3DFMT_V8U8:
		case D3DFMT_L6V5U5:
		case D3DFMT_L16:
		case D3DFMT_R16F:
		case D3DFMT_D16:
		case D3DFMT_D16_LOCKABLE:
		case D3DFMT_YUY2:
		case D3DFMT_UYVY:
			return {1, 1, 2};
		case D3DFMT_R8G8B8:
			return {1, 1, 3};
		case D3DFMT_A16B16G16R16:
		case D3DFMT_A16B16G16R16F:
		case D3DFMT_Q16W16V16U16:
		case D3DFMT_G32R32F:
			return {1, 1, 8};
		case D3DFMT_A32B32G32R32F:
			return {1, 1, 16};
		default:
			return {1, 1, 4};
		}
	}
} // namespace d3d9
