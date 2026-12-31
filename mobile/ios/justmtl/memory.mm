#include "memory.h"
#include <algorithm>
#include <list>

namespace justmtl
{
	struct BufferPiece
	{
		id<MTLBuffer> buffer;
		RoomKind kind;
		Ranges ranges;
		int emptyFrames;
	};

	namespace
	{
		constexpr u64 kPiece = 16 << 20;
		constexpr u64 kRoomAlignment = 256; // what a Mac wants for constants, and any chip for rows of pixels

		std::list<BufferPiece> s_buffers;

		BufferPiece* AddPiece(u64 size, RoomKind kind)
		{
			id<MTLBuffer> const buffer = [g_chip.device newBufferWithLength:size options:MTLResourceStorageModeShared];
			if (!buffer)
			{
				Log("no memory for a buffer of %llu bytes", (unsigned long long)size);
				return nullptr;
			}
			s_buffers.push_back({buffer, kind, Ranges(size), 0});
			return &s_buffers.back();
		}

		void RemovePiece(const BufferPiece& piece)
		{
			s_buffers.remove_if([&](const BufferPiece& other) { return &other == &piece; });
		}
	} // namespace

	Room TakeRoom(u64 size, RoomKind kind)
	{
		size = (std::max<u64>(size, 1) + kRoomAlignment - 1) / kRoomAlignment * kRoomAlignment;
		Room room = {};
		room.size = size;
		for (BufferPiece& piece : s_buffers)
		{
			if (piece.kind == kind && piece.ranges.Take(size, kRoomAlignment, room.at))
			{
				room.piece = &piece;
				break;
			}
		}
		if (!room.piece)
		{
			room.piece = AddPiece(std::max(size, kPiece), kind);
			if (!room.piece)
			{
				return {};
			}
			room.piece->ranges.Take(size, kRoomAlignment, room.at);
		}
		room.buffer = room.piece->buffer;
		room.data = static_cast<u8*>(room.piece->buffer.contents) + room.at;
		return room;
	}

	void GiveRoom(Room& room)
	{
		if (room.piece)
		{
			BufferPiece* const piece = room.piece;
			piece->ranges.Give(room.at, room.size);
			const auto others = std::count_if(s_buffers.begin(), s_buffers.end(),
				[&](const BufferPiece& other) { return other.kind == piece->kind; });
			if (piece->ranges.IsEmpty() && others > 1) // (one stays, for the next time)
			{
				RemovePiece(*piece);
			}
		}
		room = {};
	}

	void TrimRooms()
	{
		constexpr int kCalmFrames = 300;
		for (BufferPiece& piece : s_buffers)
		{
			piece.emptyFrames = piece.ranges.IsEmpty() ? piece.emptyFrames + 1 : 0;
			if (piece.emptyFrames > kCalmFrames)
			{
				RemovePiece(piece); // (one at a time)
				return;
			}
		}
	}

	void LogMemory()
	{
		constexpr double kMegabyte = 1 << 20;
		u64 all = 0, free = 0;
		for (const BufferPiece& piece : s_buffers)
		{
			all += piece.buffer.length;
			free += piece.ranges.Free();
		}
		Log("memory: %.0f MB, of which buffers %.0f (%.0f free)", double(g_chip.device.currentAllocatedSize) / kMegabyte,
			double(all) / kMegabyte, double(free) / kMegabyte);
	}
} // namespace justmtl
