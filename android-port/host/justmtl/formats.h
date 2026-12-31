// Direct3D's formats for pictures and vertices, and what they are in Metal.
#pragma once
#include "driver.h"

namespace justmtl
{
	struct Format
	{
		D3DFORMAT name;              // Direct3D's; D3DFMT_UNKNOWN: there is no such format here
		MTLPixelFormat plain, srgb;  // srgb: invalid when there is none
		MTLTextureSwizzleChannels parts; // how a shader gets it
		u8 blockSide, blockBytes;    // the smallest piece that it is stored in: a pixel, or 4x4 of them
		bool isDepth, hasStencil; // (the stencil is a picture of its own: Picture::Stencil)
		bool isCompared; // a shader that reads it gets the outcome of a comparison
		bool hasAlpha;
		bool canSmooth; // the chip can mix its texels
		bool isTarget;  // it can be drawn to

		bool IsDepth() const { return isDepth; }

		// How many bytes a row and a picture take.
		u32 RowBytes(u32 width) const { return (width + blockSide - 1) / blockSide * blockBytes; }

		u32 Rows(u32 height) const { return (height + blockSide - 1) / blockSide; }
	};

	const D3DFORMAT kReadableDepth = D3DFORMAT(MAKEFOURCC('I', 'N', 'T', 'Z'));

	const Format& FormatOf(D3DFORMAT name);

	// Whether the game can use it like that. usage: D3DUSAGE_...
	bool CanBeUsed(const Format& format, DWORD usage, D3DRESOURCETYPE type);

	// For a part of a vertex. Invalid: it has none.
	MTLVertexFormat FormatOfVertex(D3DDECLTYPE type);
} // namespace justmtl
