#include "picture.h"
#include "device9.h"
#include <algorithm>

namespace justmtl
{
	Extent Extent::At(u32 level) const
	{
		return {std::max(width >> level, 1u), std::max(height >> level, 1u), std::max(depth >> level, 1u)};
	}

	static MTLTextureType TypeOf(Kind kind)
	{
		return kind == Kind::k2D ? MTLTextureType2D : kind == Kind::kCube ? MTLTextureTypeCube : MTLTextureType3D;
	}

	Picture::Picture(const Format& format, Kind kind, Extent extent, u32 levels, bool isTarget)
		: m_format(format), m_kind(kind), m_extent(extent), m_levels(levels), m_isOwn(true)
	{
		MTLTextureDescriptor* const wanted = [MTLTextureDescriptor new];
		wanted.textureType = TypeOf(kind);
		wanted.pixelFormat = format.plain;
		wanted.width = extent.width;
		wanted.height = extent.height;
		wanted.depth = extent.depth;
		wanted.mipmapLevelCount = levels;
		wanted.storageMode = MTLStorageModePrivate;
		wanted.usage = MTLTextureUsageShaderRead | (isTarget ? MTLTextureUsageRenderTarget : 0);
		m_texture = [g_chip.device newTextureWithDescriptor:wanted];
		if (!m_texture)
		{
			Log("no memory for a picture of %ux%u", extent.width, extent.height);
		}
	}

	Picture::Picture(const Format& format, id<MTLTexture> texture, Extent extent)
		: hasContent(true), m_format(format), m_kind(Kind::k2D), m_extent(extent), m_levels(1), m_isOwn(false),
		  m_texture(texture)
	{
	}

	Picture::~Picture()
	{
		if (g_device9)
		{
			g_device9->GetPainter().Forget(*this);
		}
	}

	id<MTLTexture> Picture::ReadView(bool isSrgb)
	{
		isSrgb = isSrgb && CanBeSrgb();
		__strong id<MTLTexture>& view = m_readViews[isSrgb];
		if (!view)
		{
			const MTLTextureSwizzleChannels& parts = m_format.parts;
			const bool isPlain = parts.red == MTLTextureSwizzleRed && parts.green == MTLTextureSwizzleGreen &&
								 parts.blue == MTLTextureSwizzleBlue && parts.alpha == MTLTextureSwizzleAlpha;
			view = isPlain && !isSrgb ? m_texture
									  : [m_texture newTextureViewWithPixelFormat:isSrgb ? m_format.srgb : m_format.plain
																	 textureType:TypeOf(m_kind)
																		  levels:NSMakeRange(0, m_levels)
																		  slices:NSMakeRange(0, Layers())
																		 swizzle:parts];
		}
		return view;
	}

	id<MTLTexture> Picture::TargetView(bool isSrgb)
	{
		if (!isSrgb || !CanBeSrgb())
		{
			return m_texture;
		}
		if (!m_srgbTarget)
		{
			m_srgbTarget = [m_texture newTextureViewWithPixelFormat:m_format.srgb];
		}
		return m_srgbTarget;
	}
} // namespace justmtl
