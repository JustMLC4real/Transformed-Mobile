// A picture in the graphics chip's memory. (Metal sees to it by itself that one use of it waits for another.)
#pragma once
#include "formats.h"
#include "memory.h"

namespace justmtl
{
	enum class Kind : u8
	{
		k2D,
		kCube,
		kVolume
	};

	struct Extent
	{
		u32 width, height, depth;

		Extent At(u32 level) const;
	};

	class Picture
	{
	public:
		// isTarget: it can be drawn to.
		Picture(const Format& format, Kind kind, Extent extent, u32 levels, bool isTarget);
		// One of the window's.
		Picture(const Format& format, id<MTLTexture> texture, Extent extent);
		~Picture();
		Picture(const Picture&) = delete;

		id<MTLTexture> Texture() const { return m_texture; }

		const Format& GetFormat() const { return m_format; }

		Extent GetExtent() const { return m_extent; }

		u32 Levels() const { return m_levels; }

		u32 Layers() const { return m_kind == Kind::kCube ? 6 : 1; }

		Kind GetKind() const { return m_kind; }

		// How a shader sees all of it. isSrgb: with its values made linear.
		id<MTLTexture> ReadView(bool isSrgb);
		// To draw to.
		id<MTLTexture> TargetView(bool isSrgb);

		// The stencil that goes with a depth. It is made when it is first asked for: most depths never have one used.
		id<MTLTexture> Stencil();

		// The window's pictures have one format.
		bool CanBeSrgb() const { return m_isOwn && m_format.srgb != MTLPixelFormatInvalid; }

		u64 lastBatch = 0;       // that used it, other than to fill it before all else
		bool hasContent = false; // something was put in it
		bool hasStencilContent = false;
		int leastAlpha = 255; // that the game put in it, of 255 (least_alpha.h); 0 when it isn't known

	private:
		const Format& m_format;
		const Kind m_kind;
		const Extent m_extent;
		const u32 m_levels;
		const bool m_isOwn;
		id<MTLTexture> m_texture;
		id<MTLTexture> m_readViews[2], m_srgbTarget, m_stencil;
	};
} // namespace justmtl
