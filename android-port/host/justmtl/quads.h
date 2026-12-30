// Two small programs of our own, for what Metal has no command for: clearing a part of what is drawn to amid a step, and
// copying a picture into one of another size or format.
#pragma once
#include "copies.h"
#include "programs.h"

namespace justmtl
{
	struct ClearingValues
	{
		u32 colours; // which of them, a bit for each
		float colour[4];
		bool clearsDepth, clearsStencil;
		float depth;
		u32 stencil;
	};

	// It changes the program, the depth's state, the cull mode, the viewport, the scissors and the first two buffers.
	void ClearParts(Commands commands, const TargetFormats& formats, const ClearingValues& values,
		const std::vector<MTLScissorRect>& parts, u32 width, u32 height);

	void DrawCopy(Picture& from, const PicturePart& source, Picture& to, const PicturePart& target, bool isSmooth);
} // namespace justmtl
