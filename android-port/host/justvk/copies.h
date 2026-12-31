// Filling pictures, copying them, and reading them back, for Direct3D's side. Vulkan does it in vulkan/copies.cpp, Metal in
// host/justmtl/copies.mm.
#pragma once
#include "picture.h"

namespace justvk
{
	// Pixels of one level of one side of a picture, as they lie in a room: rows of so many bytes.
	struct PixelBox
	{
		u32 level, layer;
		D3DBOX box;
		u32 pitch;
	};

	void FillPart(Picture& picture, const PixelBox& part, const Room& from);
	// It is there when the batch of now is done.
	void ReadPart(Picture& picture, const PixelBox& part, const Room& to);

	struct PicturePart
	{
		u32 level, layer;
		RECT rect;
	};

	// isSmooth: when the two aren't as large.
	void CopyPart(Picture& from, const PicturePart& source, Picture& to, const PicturePart& target, bool isSmooth);

	void FillColour(Picture& picture, u32 level, u32 layer, D3DCOLOR colour);
} // namespace justvk
