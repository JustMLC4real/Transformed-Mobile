#include "formats.h"
#include <unordered_map>

namespace justmtl
{
	namespace
	{
		constexpr MTLTextureSwizzle kR = MTLTextureSwizzleRed, kG = MTLTextureSwizzleGreen, kB = MTLTextureSwizzleBlue,
									kA = MTLTextureSwizzleAlpha, k0 = MTLTextureSwizzleZero, k1 = MTLTextureSwizzleOne;
		constexpr MTLTextureSwizzleChannels kSame = {kR, kG, kB, kA}, kNoAlpha = {kR, kG, kB, k1}, kRed = {kR, k1, k1, k1},
											kRedGreen = {kR, kG, k1, k1}, kGrey = {kR, kR, kR, k1};
		constexpr MTLPixelFormat kNone = MTLPixelFormatInvalid;

		Format Make(D3DFORMAT name)
		{
			const auto colour = [&](u8 bytes, MTLPixelFormat plain, MTLPixelFormat srgb = kNone,
									MTLTextureSwizzleChannels parts = kSame)
			{
				return Format{name, plain, srgb, parts, 1, bytes, false, false, false, parts.alpha != k1, true, true};
			};
			const auto only = [](Format format, bool canSmooth, bool isTarget)
			{
				format.canSmooth = canSmooth;
				format.isTarget = isTarget;
				return format;
			};
			const auto block = [&](u8 bytes, MTLPixelFormat plain, MTLPixelFormat srgb,
								   MTLTextureSwizzleChannels parts = kSame)
			{
				return Format{name, plain, srgb, parts, 4, bytes, false, false, false, parts.alpha != k1, true, false};
			};
			const auto depth = [&](u8 bytes, MTLPixelFormat plain, bool hasStencil, bool isCompared)
			{
				return Format{name, plain, kNone, kSame, 1, bytes, true, hasStencil, isCompared, true, false, true};
			};
			const Format none = {D3DFMT_UNKNOWN, kNone, kNone, kSame, 1, 4, false, false, false, false, false, false};
#if TARGET_OS_OSX
			// (a Mac's Metal has no pixels of two bytes for those)
			const auto twoBytes = [&](MTLPixelFormat, MTLTextureSwizzleChannels) { return none; };
#define TWO_BYTES(name) kNone
#else
			const auto twoBytes = [&](MTLPixelFormat plain, MTLTextureSwizzleChannels parts)
			{
				return colour(2, plain, kNone, parts);
			};
#define TWO_BYTES(name) MTLPixelFormat##name
#endif
			if (!g_chip.hasPackedPc && (name == D3DFMT_DXT1 || name == D3DFMT_DXT2 || name == D3DFMT_DXT3 ||
										   name == D3DFMT_DXT4 || name == D3DFORMAT(MAKEFOURCC('A', 'T', 'I', '1')) ||
										   name == D3DFORMAT(MAKEFOURCC('A', 'T', 'I', '2'))))
			{
				return none;
			}
// (those of the PC are only asked for where the chip says it has them)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
			switch (u32(name))
			{
			case D3DFMT_A8R8G8B8:
				return colour(4, MTLPixelFormatBGRA8Unorm, MTLPixelFormatBGRA8Unorm_sRGB);
			case D3DFMT_X8R8G8B8:
				return colour(4, MTLPixelFormatBGRA8Unorm, MTLPixelFormatBGRA8Unorm_sRGB, kNoAlpha);
			case D3DFMT_A8B8G8R8:
				return colour(4, MTLPixelFormatRGBA8Unorm, MTLPixelFormatRGBA8Unorm_sRGB);
			case D3DFMT_X8B8G8R8:
				return colour(4, MTLPixelFormatRGBA8Unorm, MTLPixelFormatRGBA8Unorm_sRGB, kNoAlpha);
			case D3DFMT_R5G6B5:
				return twoBytes(TWO_BYTES(B5G6R5Unorm), kNoAlpha);
			case D3DFMT_A1R5G5B5:
				return twoBytes(TWO_BYTES(BGR5A1Unorm), kSame);
			case D3DFMT_X1R5G5B5:
				return twoBytes(TWO_BYTES(BGR5A1Unorm), kNoAlpha);
			// (four times four bits: Metal has red highest and alpha lowest, Direct3D alpha highest and blue lowest)
			case D3DFMT_A4R4G4B4:
				return only(twoBytes(TWO_BYTES(ABGR4Unorm), {kG, kB, kA, kR}), true, false);
			case D3DFMT_X4R4G4B4:
				return only(twoBytes(TWO_BYTES(ABGR4Unorm), {kG, kB, kA, k1}), true, false);
			case D3DFMT_A8:
				return colour(1, MTLPixelFormatR8Unorm, kNone, {k0, k0, k0, kR});
			case D3DFMT_L8:
				return colour(1, MTLPixelFormatR8Unorm, kNone, kGrey);
			case D3DFMT_A8L8:
				return colour(2, MTLPixelFormatRG8Unorm, kNone, {kR, kR, kR, kG});
			case D3DFMT_L16:
				return colour(2, MTLPixelFormatR16Unorm, kNone, kGrey);
			case D3DFMT_G16R16:
				return colour(4, MTLPixelFormatRG16Unorm, kNone, kRedGreen);
			case D3DFMT_A16B16G16R16:
				return colour(8, MTLPixelFormatRGBA16Unorm);
			case D3DFMT_A2R10G10B10:
				return colour(4, MTLPixelFormatBGR10A2Unorm);
			case D3DFMT_A2B10G10R10:
				return colour(4, MTLPixelFormatRGB10A2Unorm);
			case D3DFMT_V8U8:
				return colour(2, MTLPixelFormatRG8Snorm, kNone, kRedGreen);
			case D3DFMT_Q8W8V8U8:
				return colour(4, MTLPixelFormatRGBA8Snorm);
			case D3DFMT_V16U16:
				return colour(4, MTLPixelFormatRG16Snorm, kNone, kRedGreen);
			case D3DFMT_Q16W16V16U16:
				return colour(8, MTLPixelFormatRGBA16Snorm);
			case D3DFMT_R16F:
				return colour(2, MTLPixelFormatR16Float, kNone, kRed);
			case D3DFMT_G16R16F:
				return colour(4, MTLPixelFormatRG16Float, kNone, kRedGreen);
			case D3DFMT_A16B16G16R16F:
				return colour(8, MTLPixelFormatRGBA16Float);
			case D3DFMT_R32F:
				return only(colour(4, MTLPixelFormatR32Float, kNone, kRed), false, true);
			case D3DFMT_G32R32F:
				return only(colour(8, MTLPixelFormatRG32Float, kNone, kRedGreen), false, true);
			case D3DFMT_A32B32G32R32F:
				return only(colour(16, MTLPixelFormatRGBA32Float), false, true);
			case D3DFMT_DXT1:
				return block(8, MTLPixelFormatBC1_RGBA, MTLPixelFormatBC1_RGBA_sRGB);
			case D3DFMT_DXT2:
			case D3DFMT_DXT3:
				return block(16, MTLPixelFormatBC2_RGBA, MTLPixelFormatBC2_RGBA_sRGB);
			case D3DFMT_DXT4:
				return block(16, MTLPixelFormatBC3_RGBA, MTLPixelFormatBC3_RGBA_sRGB);
			case D3DFMT_DXT5:
				// (the pixels come in as ASTC already where the chip hasn't the PC's: host/d3d9/formats.h)
				return g_chip.hasPackedPc ? block(16, MTLPixelFormatBC3_RGBA, MTLPixelFormatBC3_RGBA_sRGB)
										  : block(16, MTLPixelFormatASTC_4x4_LDR, MTLPixelFormatASTC_4x4_sRGB);
			case MAKEFOURCC('A', 'T', 'I', '1'):
				return block(8, MTLPixelFormatBC4_RUnorm, kNone, kRed);
			case MAKEFOURCC('A', 'T', 'I', '2'):
				return block(16, MTLPixelFormatBC5_RGUnorm, kNone, {kG, kR, k1, k1});
			case D3DFMT_D16:
			case D3DFMT_D16_LOCKABLE:
				return depth(2, MTLPixelFormatDepth16Unorm, false, true);
			case D3DFMT_D24S8:
			case D3DFMT_D24X8:
				return depth(4, MTLPixelFormatDepth32Float_Stencil8, true, true);
			case kReadableDepth:
				return depth(4, MTLPixelFormatDepth32Float_Stencil8, true, false);
			default:
				return none;
			}
#pragma clang diagnostic pop
#undef TWO_BYTES
		}
	} // namespace

	const Format& FormatOf(D3DFORMAT name)
	{
		static std::unordered_map<u32, Format> s_formats; // (the caller holds the device)
		const auto found = s_formats.find(u32(name));
		return found != s_formats.end() ? found->second : s_formats.emplace(u32(name), Make(name)).first->second;
	}

	bool CanBeUsed(const Format& format, DWORD usage, D3DRESOURCETYPE type)
	{
		const bool isTarget = usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING);
		return format.name != D3DFMT_UNKNOWN && !(usage & D3DUSAGE_DEPTHSTENCIL && !format.isDepth) &&
			   !(usage & (D3DUSAGE_QUERY_SRGBREAD | D3DUSAGE_QUERY_SRGBWRITE) && !format.srgb) &&
			   !(isTarget && (!format.isTarget || format.isDepth || type == D3DRTYPE_VOLUMETEXTURE)) &&
			   !(usage & D3DUSAGE_QUERY_FILTER && !format.canSmooth);
	}

	MTLVertexFormat FormatOfVertex(D3DDECLTYPE type)
	{
		switch (type)
		{
		case D3DDECLTYPE_FLOAT1:
			return MTLVertexFormatFloat;
		case D3DDECLTYPE_FLOAT2:
			return MTLVertexFormatFloat2;
		case D3DDECLTYPE_FLOAT3:
			return MTLVertexFormatFloat3;
		case D3DDECLTYPE_FLOAT4:
			return MTLVertexFormatFloat4;
		case D3DDECLTYPE_D3DCOLOR:
			return MTLVertexFormatUChar4Normalized_BGRA;
		case D3DDECLTYPE_UBYTE4N:
			return MTLVertexFormatUChar4Normalized;
		case D3DDECLTYPE_SHORT2N:
			return MTLVertexFormatShort2Normalized;
		case D3DDECLTYPE_SHORT4N:
			return MTLVertexFormatShort4Normalized;
		case D3DDECLTYPE_USHORT2N:
			return MTLVertexFormatUShort2Normalized;
		case D3DDECLTYPE_USHORT4N:
			return MTLVertexFormatUShort4Normalized;
		case D3DDECLTYPE_DEC3N:
			return MTLVertexFormatInt1010102Normalized;
		case D3DDECLTYPE_FLOAT16_2:
			return MTLVertexFormatHalf2;
		case D3DDECLTYPE_FLOAT16_4:
			return MTLVertexFormatHalf4;
		default: // (whole numbers that a shader wants as floats: Metal has none, and the game doesn't use them)
			return MTLVertexFormatInvalid;
		}
	}
} // namespace justmtl
