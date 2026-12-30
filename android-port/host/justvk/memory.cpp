#include "memory.h"
#include <algorithm>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>

namespace justvk
{
	struct MemoryPiece
	{
		VkDeviceMemory memory;
		u32 type;
		Ranges ranges;
	};

	struct BufferPiece
	{
		VkBuffer buffer;
		VkDeviceMemory memory;
		u8* data;
		RoomKind kind;
		u64 size;
		Ranges ranges;
		int emptyFrames;
	};

	namespace
	{
		constexpr u64 kPictures = 64 << 20, kBuffers = 16 << 20;
		constexpr u64 kRoomAlignment = 256; // what the driver may want at most for constants

		std::list<MemoryPiece> s_pieces;
		std::list<BufferPiece> s_buffers;
		u64 s_taken; // from the driver

		// -1: there is none. avoid: only when there is no other.
		int FindType(u32 allowed, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags avoid)
		{
			int found = -1;
			for (u32 i = 0; i < g_chip.memory.memoryTypeCount; ++i)
			{
				const VkMemoryPropertyFlags flags = g_chip.memory.memoryTypes[i].propertyFlags;
				if (!(allowed >> i & 1) || (flags & wanted) != wanted)
				{
					continue;
				}
				if (!(flags & avoid))
				{
					return int(i);
				}
				found = found < 0 ? int(i) : found;
			}
			return found;
		}

		VkDeviceMemory Allocate(u64 size, u32 type, const void* next)
		{
			VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, next};
			info.allocationSize = size;
			info.memoryTypeIndex = type;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			if (Check(vk.AllocateMemory(g_chip.device, &info, nullptr, &memory), "vkAllocateMemory"))
			{
				s_taken += size;
			}
			return memory;
		}

		void Free(VkDeviceMemory memory, u64 size)
		{
			vk.FreeMemory(g_chip.device, memory, nullptr);
			s_taken -= size;
		}

		// All of it stays reachable for the processor.
		BufferPiece* AddBuffers(u64 size, RoomKind kind)
		{
			static const VkBufferUsageFlags kUsages[] = {VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
															 VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
															 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
				VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_BUFFER_USAGE_TRANSFER_DST_BIT};
			VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
			info.size = size;
			info.usage = kUsages[int(kind)];
			VkBuffer buffer = VK_NULL_HANDLE;
			if (!Check(vk.CreateBuffer(g_chip.device, &info, nullptr, &buffer), "vkCreateBuffer"))
			{
				return nullptr;
			}
			VkMemoryRequirements needs;
			vk.GetBufferMemoryRequirements(g_chip.device, buffer, &needs);
			const VkMemoryPropertyFlags kShared =
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
			// (what the chip reads often shouldn't have to go by the processor's own memory of it)
			int type = kind == RoomKind::kForChip
						   ? FindType(needs.memoryTypeBits, kShared | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
								 VK_MEMORY_PROPERTY_HOST_CACHED_BIT)
						   : FindType(needs.memoryTypeBits, kShared | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, 0);
			type = type < 0 ? FindType(needs.memoryTypeBits, kShared, 0) : type;
			const VkDeviceMemory memory = type < 0 ? VK_NULL_HANDLE : Allocate(needs.size, u32(type), nullptr);
			void* data = nullptr;
			if (!memory || !Check(vk.BindBufferMemory(g_chip.device, buffer, memory, 0), "vkBindBufferMemory") ||
				!Check(vk.MapMemory(g_chip.device, memory, 0, VK_WHOLE_SIZE, 0, &data), "vkMapMemory"))
			{
				vk.DestroyBuffer(g_chip.device, buffer, nullptr);
				return nullptr;
			}
			s_buffers.push_back({buffer, memory, static_cast<u8*>(data), kind, needs.size, Ranges(size), 0});
			return &s_buffers.back();
		}

		void RemoveBuffers(BufferPiece& piece)
		{
			vk.DestroyBuffer(g_chip.device, piece.buffer, nullptr);
			Free(piece.memory, piece.size);
			s_buffers.remove_if([&](const BufferPiece& other) { return &other == &piece; });
		}
	} // namespace

	// ---- Ranges

	bool Ranges::Take(u64 size, u64 alignment, u64& at)
	{
		for (auto range = m_free.begin(); range != m_free.end(); ++range)
		{
			const u64 start = range->first, room = range->second;
			at = (start + alignment - 1) / alignment * alignment;
			if (at + size > start + room)
			{
				continue;
			}
			m_free.erase(range);
			if (at > start)
			{
				m_free[start] = at - start;
			}
			if (at + size < start + room)
			{
				m_free[at + size] = start + room - at - size;
			}
			return true;
		}
		return false;
	}

	void Ranges::Give(u64 at, u64 size)
	{
		auto next = m_free.lower_bound(at);
		if (next != m_free.end() && next->first == at + size)
		{
			size += next->second;
			next = m_free.erase(next);
		}
		if (next != m_free.begin())
		{
			const auto before = std::prev(next);
			if (before->first + before->second == at)
			{
				before->second += size;
				return;
			}
		}
		m_free.emplace_hint(next, at, size);
	}

	u64 Ranges::Free() const
	{
		return std::accumulate(
			m_free.begin(), m_free.end(), u64(0), [](u64 sum, const auto& range) { return sum + range.second; });
	}

	// ---- pictures

	Memory TakeMemory(VkImage image)
	{
		VkMemoryDedicatedRequirements alone = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
		VkMemoryRequirements2 needs = {VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2, &alone};
		VkImageMemoryRequirementsInfo2 of = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2};
		of.image = image;
		vk.GetImageMemoryRequirements2(g_chip.device, &of, &needs);
		const VkMemoryRequirements& need = needs.memoryRequirements;
		int type =
			FindType(need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
		type = type < 0 ? FindType(need.memoryTypeBits, 0, 0) : type;

		Memory taken = {};
		taken.size = need.size;
		if (alone.prefersDedicatedAllocation || alone.requiresDedicatedAllocation || need.size > kPictures / 4)
		{
			VkMemoryDedicatedAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
			info.image = image;
			taken.memory = Allocate(need.size, u32(type), &info);
		}
		else
		{
			for (MemoryPiece& piece : s_pieces)
			{
				if (piece.type == u32(type) && piece.ranges.Take(need.size, need.alignment, taken.at))
				{
					taken.memory = piece.memory;
					taken.piece = &piece;
					break;
				}
			}
			if (!taken.piece)
			{
				if (const VkDeviceMemory memory = Allocate(kPictures, u32(type), nullptr))
				{
					s_pieces.push_back({memory, u32(type), Ranges(kPictures)});
					taken.piece = &s_pieces.back();
					taken.memory = memory;
					taken.piece->ranges.Take(need.size, need.alignment, taken.at);
				}
			}
		}
		if (taken.memory)
		{
			Check(vk.BindImageMemory(g_chip.device, image, taken.memory, taken.at), "vkBindImageMemory");
		}
		return taken;
	}

	void GiveMemory(Memory& memory)
	{
		if (!memory.memory)
		{
			return;
		}
		if (!memory.piece)
		{
			Free(memory.memory, memory.size);
		}
		else
		{
			memory.piece->ranges.Give(memory.at, memory.size);
			if (memory.piece->ranges.IsEmpty())
			{
				Free(memory.memory, kPictures);
				s_pieces.remove_if([&](const MemoryPiece& piece) { return &piece == memory.piece; });
			}
		}
		memory = {};
	}

	// ---- buffers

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
			room.piece = AddBuffers(std::max(size, kBuffers), kind);
			if (!room.piece)
			{
				return {};
			}
			room.piece->ranges.Take(size, kRoomAlignment, room.at);
		}
		room.buffer = room.piece->buffer;
		room.data = room.piece->data + room.at;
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
				RemoveBuffers(*piece);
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
				RemoveBuffers(piece); // (one at a time)
				return;
			}
		}
	}

	void LogMemory()
	{
		constexpr double kMegabyte = 1 << 20;
		static const char* const kNames[] = {"for the chip", "to copy", "from the chip"};
		u64 free = 0, shared = 0;
		for (const MemoryPiece& piece : s_pieces)
		{
			free += piece.ranges.Free();
		}
		std::string text;
		for (int kind = 0; kind < int(RoomKind::kCount); ++kind)
		{
			u64 all = 0, spare = 0;
			for (const BufferPiece& piece : s_buffers)
			{
				all += piece.kind == RoomKind(kind) ? piece.size : 0;
				spare += piece.kind == RoomKind(kind) ? piece.ranges.Free() : 0;
			}
			char part[100];
			snprintf(part, sizeof(part), ", %s %.0f (%.0f free)", kNames[kind], double(all) / kMegabyte,
				double(spare) / kMegabyte);
			text += part;
			shared += all;
		}
		Log("memory: %.0f MB, of which pictures %.0f (%.0f free)%s", double(s_taken) / kMegabyte,
			double(s_taken - shared) / kMegabyte, double(free) / kMegabyte, text.c_str());
	}
} // namespace justvk
