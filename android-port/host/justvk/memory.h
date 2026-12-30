// Memory for pictures and buffers, taken from the driver in large pieces and handed out in small ones.
#pragma once
#include "driver.h"
#include <map>

namespace justvk
{
	// Which parts of a piece are free.
	class Ranges
	{
	public:
		explicit Ranges(u64 size) : m_free{{0, size}}, m_size(size) {}

		// False: there is no room.
		bool Take(u64 size, u64 alignment, u64& at);
		void Give(u64 at, u64 size);

		u64 Free() const;

		bool IsEmpty() const { return m_free.size() == 1 && m_free.begin()->second == m_size; }

	private:
		std::map<u64, u64> m_free; // from where, how much
		u64 m_size;
	};

	struct MemoryPiece;

	// For one picture.
	struct Memory
	{
		VkDeviceMemory memory;
		u64 at, size;
		MemoryPiece* piece; // nullptr: it has its own
	};

	Memory TakeMemory(VkImage image);
	void GiveMemory(Memory& memory);

	struct BufferPiece;

	// A part of a buffer that the processor writes and the graphics chip reads: vertices, indices, constants or pixels.
	struct Room
	{
		VkBuffer buffer;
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
	// Once a frame: what was only needed while loading goes back to the driver after a while.
	void TrimRooms();

	// How much there is of it all, for the log.
	void LogMemory();
} // namespace justvk
