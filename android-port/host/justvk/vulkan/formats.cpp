#include "formats.h"
#include "ways.h"
#include <unordered_map>

namespace justvk
{
	namespace
	{
		constexpr VkComponentSwizzle kR = VK_COMPONENT_SWIZZLE_R, kG = VK_COMPONENT_SWIZZLE_G,
									 kB = VK_COMPONENT_SWIZZLE_B, kA = VK_COMPONENT_SWIZZLE_A,
									 k0 = VK_COMPONENT_SWIZZLE_ZERO, k1 = VK_COMPONENT_SWIZZLE_ONE;
		constexpr VkComponentMapping kSame = {kR, kG, kB, kA}, kNoAlpha = {kR, kG, kB, k1}, kRed = {kR, k1, k1, k1},
									 kRedGreen = {kR, kG, k1, k1}, kGrey = {kR, kR, kR, k1}, kAllRed = {kR, kR, kR, kR};
		constexpr VkImageAspectFlags kColour = VK_IMAGE_ASPECT_COLOR_BIT, kDepth = VK_IMAGE_ASPECT_DEPTH_BIT,
									 kStencil = VK_IMAGE_ASPECT_STENCIL_BIT;
		constexpr VkFormat kNone = VK_FORMAT_UNDEFINED;

		// Each chip has one of these two.
		VkFormat DepthWithStencil()
		{
			static const bool s_has24 =
				CanUse(VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
			return s_has24 && !g_ways.careful ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_D32_SFLOAT_S8_UINT;
		}

		// Phone chips have ASTC in place of DXT5; the pixels come in as that already (host/d3d9/formats.h).
		bool IsAstcForDxt()
		{
			return !CanUse(VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) &&
				   CanUse(VK_FORMAT_ASTC_4x4_UNORM_BLOCK, VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT);
		}

		Format Make(D3DFORMAT name)
		{
			const auto colour = [&](u8 bytes, VkFormat plain, VkFormat srgb, VkComponentMapping parts = kSame)
			{
				return Format{name, plain, srgb, parts, kColour, 1, bytes, false, parts.a != k1};
			};
			const auto block = [&](u8 bytes, VkFormat plain, VkFormat srgb, VkComponentMapping parts = kSame)
			{
				return Format{name, plain, srgb, parts, kColour, 4, bytes, false, parts.a != k1};
			};
			const auto depth = [&](u8 bytes, VkFormat plain, VkImageAspectFlags aspects, bool isCompared)
			{
				return Format{name, plain, kNone, kAllRed, aspects, 1, bytes, isCompared, true};
			};
			// Two pixels of four times four bits: not every driver has them in Direct3D's order.
			const auto fourBits = [&](VkComponentSwizzle alpha)
			{
				return g_chip.hasFourBits
						   ? colour(2, VK_FORMAT_A4R4G4B4_UNORM_PACK16, kNone, {kR, kG, kB, alpha == k1 ? k1 : kA})
						   : colour(2, VK_FORMAT_B4G4R4A4_UNORM_PACK16, kNone, {kG, kR, kA, alpha == k1 ? k1 : kB});
			};
			switch (u32(name))
			{
			case D3DFMT_A8R8G8B8:
				return colour(4, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB);
			case D3DFMT_X8R8G8B8:
				return colour(4, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB, kNoAlpha);
			case D3DFMT_A8B8G8R8:
				return colour(4, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB);
			case D3DFMT_X8B8G8R8:
				return colour(4, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB, kNoAlpha);
			case D3DFMT_R5G6B5:
				return colour(2, VK_FORMAT_R5G6B5_UNORM_PACK16, kNone, kNoAlpha);
			case D3DFMT_A1R5G5B5:
				return colour(2, VK_FORMAT_A1R5G5B5_UNORM_PACK16, kNone);
			case D3DFMT_X1R5G5B5:
				return colour(2, VK_FORMAT_A1R5G5B5_UNORM_PACK16, kNone, kNoAlpha);
			case D3DFMT_A4R4G4B4:
				return fourBits(kA);
			case D3DFMT_X4R4G4B4:
				return fourBits(k1);
			case D3DFMT_A8:
				return colour(1, VK_FORMAT_R8_UNORM, kNone, {k0, k0, k0, kR});
			case D3DFMT_L8:
				return colour(1, VK_FORMAT_R8_UNORM, kNone, kGrey);
			case D3DFMT_A8L8:
				return colour(2, VK_FORMAT_R8G8_UNORM, kNone, {kR, kR, kR, kG});
			case D3DFMT_A4L4:
				return colour(1, VK_FORMAT_R4G4_UNORM_PACK8, kNone, {kG, kG, kG, kR});
			case D3DFMT_L16:
				return colour(2, VK_FORMAT_R16_UNORM, kNone, kGrey);
			case D3DFMT_G16R16:
				return colour(4, VK_FORMAT_R16G16_UNORM, kNone, kRedGreen);
			case D3DFMT_A16B16G16R16:
				return colour(8, VK_FORMAT_R16G16B16A16_UNORM, kNone);
			case D3DFMT_A2R10G10B10:
				return colour(4, VK_FORMAT_A2R10G10B10_UNORM_PACK32, kNone);
			case D3DFMT_A2B10G10R10:
				return colour(4, VK_FORMAT_A2B10G10R10_UNORM_PACK32, kNone);
			case D3DFMT_V8U8:
				return colour(2, VK_FORMAT_R8G8_SNORM, kNone, kRedGreen);
			case D3DFMT_Q8W8V8U8:
				return colour(4, VK_FORMAT_R8G8B8A8_SNORM, kNone);
			case D3DFMT_V16U16:
				return colour(4, VK_FORMAT_R16G16_SNORM, kNone, kRedGreen);
			case D3DFMT_Q16W16V16U16:
				return colour(8, VK_FORMAT_R16G16B16A16_SNORM, kNone);
			case D3DFMT_R16F:
				return colour(2, VK_FORMAT_R16_SFLOAT, kNone, kRed);
			case D3DFMT_G16R16F:
				return colour(4, VK_FORMAT_R16G16_SFLOAT, kNone, kRedGreen);
			case D3DFMT_A16B16G16R16F:
				return colour(8, VK_FORMAT_R16G16B16A16_SFLOAT, kNone);
			case D3DFMT_R32F:
				return colour(4, VK_FORMAT_R32_SFLOAT, kNone, kRed);
			case D3DFMT_G32R32F:
				return colour(8, VK_FORMAT_R32G32_SFLOAT, kNone, kRedGreen);
			case D3DFMT_A32B32G32R32F:
				return colour(16, VK_FORMAT_R32G32B32A32_SFLOAT, kNone);
			case D3DFMT_DXT1:
				return block(8, VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC1_RGBA_SRGB_BLOCK);
			case D3DFMT_DXT2:
			case D3DFMT_DXT3:
				return block(16, VK_FORMAT_BC2_UNORM_BLOCK, VK_FORMAT_BC2_SRGB_BLOCK);
			case D3DFMT_DXT4:
				return block(16, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC3_SRGB_BLOCK);
			case D3DFMT_DXT5:
				return IsAstcForDxt() ? block(16, VK_FORMAT_ASTC_4x4_UNORM_BLOCK, VK_FORMAT_ASTC_4x4_SRGB_BLOCK)
									  : block(16, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC3_SRGB_BLOCK);
			case MAKEFOURCC('A', 'T', 'I', '1'):
				return block(8, VK_FORMAT_BC4_UNORM_BLOCK, kNone, kRed);
			case MAKEFOURCC('A', 'T', 'I', '2'):
				return block(16, VK_FORMAT_BC5_UNORM_BLOCK, kNone, {kG, kR, k1, k1});
			case D3DFMT_D16:
			case D3DFMT_D16_LOCKABLE:
				return depth(2, VK_FORMAT_D16_UNORM, kDepth, true);
			case D3DFMT_D24S8:
			case D3DFMT_D24X8:
				return depth(4, DepthWithStencil(), kDepth | kStencil, true);
			case kReadableDepth:
				return depth(4, DepthWithStencil(), kDepth | kStencil, false);
			default:
				return Format{D3DFMT_UNKNOWN, kNone, kNone, kSame, 0, 1, 4, false, false};
			}
		}
	} // namespace

	const Format& FormatOf(D3DFORMAT name)
	{
		static std::unordered_map<u32, Format> s_formats; // (the caller holds the device)
		const auto found = s_formats.find(u32(name));
		if (found != s_formats.end())
		{
			return found->second;
		}
		Format format = Make(name);
		format.canSmooth = CanUse(format.plain, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
		return s_formats.emplace(u32(name), format).first->second;
	}

	bool CanBeUsed(const Format& format, DWORD usage, D3DRESOURCETYPE type)
	{
		const bool isTarget = usage & D3DUSAGE_RENDERTARGET, isDepth = usage & D3DUSAGE_DEPTHSTENCIL;
		const bool isSrgb = usage & (D3DUSAGE_QUERY_SRGBREAD | D3DUSAGE_QUERY_SRGBWRITE);
		if (format.name == D3DFMT_UNKNOWN || (isDepth && !format.IsDepth()) ||
			(isSrgb && format.srgb == VK_FORMAT_UNDEFINED) || (isTarget && type == D3DRTYPE_VOLUMETEXTURE))
		{
			return false;
		}
		VkFormatFeatureFlags features = type == D3DRTYPE_SURFACE ? 0 : VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
		features |= isTarget ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT : 0;
		features |= isDepth ? VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT : 0;
		features |= usage & D3DUSAGE_QUERY_FILTER ? VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT : 0;
		features |= usage & D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT : 0;
		return CanUse(isSrgb ? format.srgb : format.plain, features);
	}

	VkFormat FormatOfVertex(D3DDECLTYPE type)
	{
		switch (type)
		{
		case D3DDECLTYPE_FLOAT1:
			return VK_FORMAT_R32_SFLOAT;
		case D3DDECLTYPE_FLOAT2:
			return VK_FORMAT_R32G32_SFLOAT;
		case D3DDECLTYPE_FLOAT3:
			return VK_FORMAT_R32G32B32_SFLOAT;
		case D3DDECLTYPE_FLOAT4:
			return VK_FORMAT_R32G32B32A32_SFLOAT;
		case D3DDECLTYPE_D3DCOLOR:
			return VK_FORMAT_B8G8R8A8_UNORM;
		case D3DDECLTYPE_UBYTE4:
			return VK_FORMAT_R8G8B8A8_USCALED;
		case D3DDECLTYPE_SHORT2:
			return VK_FORMAT_R16G16_SSCALED;
		case D3DDECLTYPE_SHORT4:
			return VK_FORMAT_R16G16B16A16_SSCALED;
		case D3DDECLTYPE_UBYTE4N:
			return VK_FORMAT_R8G8B8A8_UNORM;
		case D3DDECLTYPE_SHORT2N:
			return VK_FORMAT_R16G16_SNORM;
		case D3DDECLTYPE_SHORT4N:
			return VK_FORMAT_R16G16B16A16_SNORM;
		case D3DDECLTYPE_USHORT2N:
			return VK_FORMAT_R16G16_UNORM;
		case D3DDECLTYPE_USHORT4N:
			return VK_FORMAT_R16G16B16A16_UNORM;
		case D3DDECLTYPE_UDEC3:
			return VK_FORMAT_A2B10G10R10_USCALED_PACK32;
		case D3DDECLTYPE_DEC3N:
			return VK_FORMAT_A2B10G10R10_SNORM_PACK32;
		case D3DDECLTYPE_FLOAT16_2:
			return VK_FORMAT_R16G16_SFLOAT;
		case D3DDECLTYPE_FLOAT16_4:
			return VK_FORMAT_R16G16B16A16_SFLOAT;
		default:
			return VK_FORMAT_UNDEFINED;
		}
	}
} // namespace justvk
