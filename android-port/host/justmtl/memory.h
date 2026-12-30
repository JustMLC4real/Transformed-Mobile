// Memory that the processor writes and the graphics chip reads, or the other way round, taken from Metal in large pieces and
// handed out in small ones. (A picture is one thing of Metal's by itself.)
#pragma once
#include "ranges.h"

namespace justmtl
{
	struct BufferPiece;

	struct Room
	{
		__unsafe_unretained id<MTLBuffer> buffer; // (its piece holds it)
		u64 at, size;
		u8* data;
		BufferPiece* piece;
	};

	enum class RoomKind : u8
	{
		kForChip,  // the chip reads it again and again: vertices, indices and constants
		kToCopy,   // on its way to a picture
		kFromChip, // a picture for the processor
		kCount
	};

	Room TakeRoom(u64 size, RoomKind kind);
	void GiveRoom(Room& room);
	// Once a frame: what was only needed while loading goes back after a while.
	void TrimRooms();

	// How much there is of it all, for the log.
	void LogMemory();
} // namespace justmtl
