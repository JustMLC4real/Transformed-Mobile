// How solid what the game draws with is at least: its textures and the colours of its vertices. (holes.h tells what for.)
#pragma once
#include "copies.h"
#include "state9.h"

namespace justmtl
{
	// Of pixels on their way to a picture, of 255. 0 as well when the format is one that this doesn't know.
	int LeastAlphaOf(const Format& format, const PixelBox& part, const u8* pixels);

	// Which vertices are drawn.
	struct VertexChoice
	{
		i32 firstVertex;
		u32 firstIndex;
		u32 count;
		bool isIndexed;
	};

	// Of the fourth byte of a colour that lies in a stream, at this place in each vertex. It is remembered as long as the game
	// writes nothing in the buffers. 0 as well when the vertices are other ones in every frame.
	int LeastAlphaOf(const State& state, u32 stream, u32 at, const VertexChoice& vertices);
} // namespace justmtl
