// Direct3D's formats for pictures and vertices, and what they are in Vulkan.
#pragma once
#include "driver.h"
#include <d3d9.h>

namespace justvk
{
	struct Format
	{
		D3DFORMAT name;           // Direct3D's; D3DFMT_UNKNOWN: there is no such format here
		VkFormat plain, srgb;     // srgb: undefined when there is none
		VkComponentMapping parts; // how a shader gets it
		VkImageAspectFlags aspects;
		u8 blockSide, blockBytes; // the smallest piece that it is stored in: a pixel, or 4x4 of them
		bool isCompared;          // a shader that reads it gets the outcome of a comparison
		bool hasAlpha;
		bool canSmooth = false; // the chip can mix its texels

		bool IsDepth() const { return aspects & VK_IMAGE_ASPECT_DEPTH_BIT; }

		// How many bytes a row and a picture take.
		u32 RowBytes(u32 width) const { return (width + blockSide - 1) / blockSide * blockBytes; }

		u32 Rows(u32 height) const { return (height + blockSide - 1) / blockSide; }
	};

	const D3DFORMAT kReadableDepth = D3DFORMAT(MAKEFOURCC('I', 'N', 'T', 'Z'));

	const Format& FormatOf(D3DFORMAT name);

	// Whether the game can use it like that. usage: D3DUSAGE_...
	bool CanBeUsed(const Format& format, DWORD usage, D3DRESOURCETYPE type);

	// For a part of a vertex. Undefined: it has none.
	VkFormat FormatOfVertex(D3DDECLTYPE type);
} // namespace justvk
