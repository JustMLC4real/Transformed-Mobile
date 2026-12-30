#include "resources9.h"
#include "device9.h"
#include "measure.h"
#include "work.h"
#include <cstring>

namespace justvk
{
	std::recursive_mutex g_deviceLock;

	template <class Interface>
	HRESULT Resource9<Interface>::GetDevice(IDirect3DDevice9** out)
	{
		return Give(m_device, out);
	}

	template class Resource9<IDirect3DVertexBuffer9>;
	template class Resource9<IDirect3DIndexBuffer9>;
	template class Resource9<IDirect3DSurface9>;
	template class Resource9<IDirect3DTexture9>;
	template class Resource9<IDirect3DCubeTexture9>;
	template class Resource9<IDirect3DVolumeTexture9>;

	// ---- BufferStore

	BufferStore::~BufferStore()
	{
		if (m_room.data)
		{
			g_work.Drop(m_room);
		}
		for (Old& old : m_old)
		{
			g_work.Drop(old.room);
		}
	}

	// Memory that the chip no longer looks at: one from before, or a new one.
	void BufferStore::TakeOther(bool isCopied)
	{
		Count(Counter::kLocksMoved);
		Room next = {};
		if (!m_old.empty() && g_work.IsDone(m_old.front().batch))
		{
			next = m_old.front().room;
			m_old.erase(m_old.begin());
		}
		else
		{
			next = TakeRoom(m_size, RoomKind::kForChip);
		}
		if (m_room.data)
		{
			if (isCopied && next.data)
			{
				memcpy(next.data, m_room.data, m_size);
			}
			if (m_usage & D3DUSAGE_DYNAMIC)
			{
				m_old.push_back({m_room, lastBatch});
			}
			else
			{
				g_work.Drop(m_room); // (it won't be filled anew each frame)
			}
		}
		m_room = next;
	}

	HRESULT BufferStore::Lock(u32 at, void** out, DWORD flags)
	{
		Guard guard(g_deviceLock);
		*out = nullptr;
		if (at >= m_size)
		{
			return D3DERR_INVALIDCALL;
		}
		const bool isEmpty = !m_room.data;
		const bool isUsed = !(flags & (D3DLOCK_NOOVERWRITE | D3DLOCK_READONLY)) && !g_work.IsDone(lastBatch);
		if (!m_room.data || isUsed)
		{
			TakeOther(!(flags & D3DLOCK_DISCARD));
			g_device9->ForgetBuffer(*this);
		}
		if (!m_room.data)
		{
			return D3DERR_OUTOFVIDEOMEMORY;
		}
		*out = m_room.data + at;
		return isEmpty ? S_FALSE : D3D_OK;
	}

	// ---- PictureStore

	namespace
	{
		constexpr u64 kMostWaiting = 48 << 20; // bytes of pixels, before they are sent off

		// Pixels on their way to the chip in the batch of now.
		void CountWaiting(u64 size)
		{
			static u64 s_batch, s_size;
			if (s_batch != g_work.Now())
			{
				s_batch = g_work.Now();
				s_size = 0;
			}
			s_size += size;
			if (s_size > kMostWaiting)
			{
				g_device9->SendWhenCalm();
			}
		}
	} // namespace

	PictureStore::PictureStore(const PictureInfo& info) : m_info(info), m_format(FormatOf(info.format))
	{
		m_parts.resize(info.levels * Layers());
		if (info.pool != D3DPOOL_SYSTEMMEM && info.pool != D3DPOOL_SCRATCH)
		{
			Guard guard(g_deviceLock);
			m_picture = std::make_unique<Picture>(m_format, info.kind, info.extent, info.levels,
				info.usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL));
		}
	}

	PictureStore::~PictureStore()
	{
		for (Part& part : m_parts)
		{
			if (part.room.data)
			{
				g_work.Drop(part.room);
			}
		}
	}

	bool PictureStore::IsPossible(const PictureInfo& info)
	{
		return FormatOf(info.format).name != D3DFMT_UNKNOWN;
	}

	D3DBOX PictureStore::WholeOf(u32 level) const
	{
		const Extent extent = m_info.extent.At(level);
		return {0, 0, extent.width, extent.height, 0, extent.depth};
	}

	// (Direct3D has rows start at each fourth byte)
	u32 PictureStore::PitchOf(u32 width) const
	{
		return (m_format.RowBytes(width) + 3) & ~3u;
	}

	u64 PictureStore::SizeOf(const D3DBOX& box) const
	{
		return u64(PitchOf(box.Right - box.Left)) * m_format.Rows(box.Bottom - box.Top) * (box.Back - box.Front);
	}

	// From a room into the chip's picture.
	void PictureStore::Copy(const Room& room, const D3DBOX& box, u32 level, u32 layer)
	{
		const Timed timed(Counter::kFills);
		Count(Counter::kFilledBytes, SizeOf(box));
		const u32 pitch = PitchOf(box.Right - box.Left);
		VkBufferImageCopy copy = {};
		copy.bufferOffset = room.at;
		copy.bufferRowLength = pitch / m_format.blockBytes * m_format.blockSide;
		copy.bufferImageHeight = m_format.Rows(box.Bottom - box.Top) * m_format.blockSide;
		copy.imageSubresource = {
			m_format.IsDepth() ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : m_format.aspects, level, layer, 1};
		copy.imageOffset = {i32(box.Left), i32(box.Top), i32(box.Front)};
		copy.imageExtent = {box.Right - box.Left, box.Bottom - box.Top, box.Back - box.Front};
		const VkCommandBuffer commands = g_device9->CommandsToFill(*m_picture);
		vk.CmdCopyBufferToImage(
			commands, room.buffer, m_picture->Image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
		g_device9->Filled(*m_picture);
	}

	// What the chip has of a picture, now. The room is the caller's.
	Room PictureStore::ReadNow(Picture& picture, const D3DBOX& box, u32 level, u32 layer)
	{
		const Room room = TakeRoom(SizeOf(box), RoomKind::kFromChip);
		if (room.data)
		{
			VkBufferImageCopy copy = {};
			copy.bufferOffset = room.at;
			copy.bufferRowLength = PitchOf(box.Right - box.Left) / m_format.blockBytes * m_format.blockSide;
			copy.bufferImageHeight = m_format.Rows(box.Bottom - box.Top) * m_format.blockSide;
			copy.imageSubresource = {
				m_format.IsDepth() ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : m_format.aspects, level, layer, 1};
			copy.imageOffset = {i32(box.Left), i32(box.Top), i32(box.Front)};
			copy.imageExtent = {box.Right - box.Left, box.Bottom - box.Top, box.Back - box.Front};
			const VkCommandBuffer commands = g_device9->CommandsToCopy(picture, Use::kCopyFrom);
			vk.CmdCopyImageToBuffer(
				commands, picture.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, room.buffer, 1, &copy);
			VkMemoryBarrier forGame = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
			forGame.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			forGame.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
			vk.CmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &forGame,
				0, nullptr, 0, nullptr);
		}
		return room;
	}

	// Waits for what the chip was to bring, and puts it in the game's memory.
	void PictureStore::Bring(Part& part, u32 level)
	{
		if (!part.batch)
		{
			return;
		}
		g_device9->WaitFor(part.batch);
		part.pixels.resize(SizeOf(WholeOf(level)));
		memcpy(part.pixels.data(), part.room.data, part.pixels.size());
		GiveRoom(part.room);
		part.batch = 0;
	}

	HRESULT PictureStore::Lock(u32 level, u32 layer, D3DLOCKED_BOX* out, const D3DBOX* box, DWORD flags)
	{
		Guard guard(g_deviceLock);
		Part& part = Find(level, layer);
		if (part.isLocked)
		{
			return D3DERR_INVALIDCALL;
		}
		const D3DBOX whole = WholeOf(level);
		part.box = box ? *box : whole;
		part.isReadOnly = flags & D3DLOCK_READONLY;
		bool isEmpty = false;
		if (!m_picture)
		{
			Bring(part, level);
			isEmpty = part.pixels.empty();
			part.pixels.resize(SizeOf(whole));
			out->RowPitch = i32(PitchOf(whole.Right));
			out->SlicePitch = i32(out->RowPitch * m_format.Rows(whole.Bottom));
			out->pBits = part.pixels.data() + part.box.Front * out->SlicePitch +
						 part.box.Top / m_format.blockSide * out->RowPitch +
						 part.box.Left / m_format.blockSide * m_format.blockBytes;
		}
		else
		{
			if (part.isFilled && !(flags & D3DLOCK_DISCARD))
			{
				// The game may leave some of it as it is, or read it.
				part.room = ReadNow(*m_picture, part.box, level, layer);
				g_device9->WaitFor(g_work.Now());
				Room own = TakeRoom(SizeOf(part.box), RoomKind::kToCopy);
				if (own.data && part.room.data)
				{
					memcpy(own.data, part.room.data, SizeOf(part.box));
				}
				GiveRoom(part.room);
				part.room = own;
			}
			else
			{
				part.room = TakeRoom(SizeOf(part.box), RoomKind::kToCopy);
				isEmpty = true;
			}
			if (!part.room.data)
			{
				return D3DERR_OUTOFVIDEOMEMORY;
			}
			out->RowPitch = i32(PitchOf(part.box.Right - part.box.Left));
			out->SlicePitch = i32(out->RowPitch * m_format.Rows(part.box.Bottom - part.box.Top));
			out->pBits = part.room.data;
		}
		part.isLocked = true;
		return isEmpty ? S_FALSE : D3D_OK;
	}

	HRESULT PictureStore::Unlock(u32 level, u32 layer)
	{
		Guard guard(g_deviceLock);
		if (level >= m_info.levels || !Find(level, layer).isLocked)
		{
			return D3DERR_INVALIDCALL;
		}
		Part& part = Find(level, layer);
		part.isLocked = false;
		if (m_picture)
		{
			if (!part.isReadOnly)
			{
				Copy(part.room, part.box, level, layer);
				part.isFilled = true;
			}
			g_work.Drop(part.room);
			CountWaiting(part.room.size);
			part.room = {};
		}
		return D3D_OK;
	}

	void PictureStore::Fill(PictureStore& from)
	{
		for (u32 layer = 0; layer < Layers(); ++layer)
		{
			for (u32 level = 0; level < std::min(m_info.levels, from.m_info.levels); ++level)
			{
				Part& source = from.Find(level, layer);
				from.Bring(source, level);
				if (source.pixels.empty())
				{
					continue;
				}
				const Room room = TakeRoom(source.pixels.size(), RoomKind::kToCopy);
				if (!room.data)
				{
					return;
				}
				memcpy(room.data, source.pixels.data(), source.pixels.size());
				Copy(room, WholeOf(level), level, layer);
				Find(level, layer).isFilled = true;
				g_work.Drop(room);
				CountWaiting(room.size);
			}
		}
	}

	void PictureStore::ReadBack(Picture& from, u32 level, u32 layer)
	{
		Part& part = Find(0, 0);
		if (part.room.data)
		{
			g_work.Drop(part.room);
		}
		part.room = ReadNow(from, WholeOf(0), level, layer);
		part.batch = part.room.data ? g_work.Now() : 0;
	}

	// ---- surfaces and textures

	Surface9::Surface9(Device9* device, Living* owner, PictureStore* store, u32 level, u32 layer)
		: NamedResource9(device, D3DRTYPE_SURFACE), m_owner(owner), m_own(owner ? nullptr : store), m_store(store),
		  m_level(level), m_layer(layer)
	{
	}

	void Describe(const PictureStore& store, u32 level, D3DSURFACE_DESC* out)
	{
		const PictureInfo& info = store.Info();
		const Extent extent = info.extent.At(level);
		*out = {
			info.format, D3DRTYPE_SURFACE, info.usage, info.pool, D3DMULTISAMPLE_NONE, 0, extent.width, extent.height};
	}

	HRESULT LockRect(PictureStore& store, u32 level, u32 layer, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags)
	{
		if (level >= store.Info().levels || layer >= store.Layers())
		{
			return D3DERR_INVALIDCALL;
		}
		D3DBOX box = {};
		if (rect)
		{
			box = {UINT(rect->left), UINT(rect->top), UINT(rect->right), UINT(rect->bottom), 0, 1};
		}
		D3DLOCKED_BOX locked = {};
		const HRESULT result = store.Lock(level, layer, &locked, rect ? &box : nullptr, flags);
		*out = {locked.RowPitch, locked.pBits};
		return result;
	}

	HRESULT Surface9::GetDesc(D3DSURFACE_DESC* out)
	{
		Describe(*m_store, m_level, out);
		return D3D_OK;
	}

	HRESULT Surface9::LockRect(D3DLOCKED_RECT* out, const RECT* rect, DWORD flags)
	{
		return justvk::LockRect(*m_store, m_level, m_layer, out, rect, flags);
	}

	HRESULT Surface9::UnlockRect()
	{
		return m_store->Unlock(m_level, m_layer);
	}

	HRESULT Texture9::GetLevelDesc(UINT level, D3DSURFACE_DESC* out)
	{
		if (level >= store.Info().levels)
		{
			return D3DERR_INVALIDCALL;
		}
		Describe(store, level, out);
		return D3D_OK;
	}

	HRESULT Texture9::GetSurfaceLevel(UINT level, IDirect3DSurface9** out)
	{
		*out = nullptr;
		return level < store.Info().levels ? Give(SurfaceOf(level, 0), out) : D3DERR_INVALIDCALL;
	}

	HRESULT Texture9::LockRect(UINT level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags)
	{
		return justvk::LockRect(store, level, 0, out, rect, flags);
	}

	HRESULT CubeTexture9::GetLevelDesc(UINT level, D3DSURFACE_DESC* out)
	{
		if (level >= store.Info().levels)
		{
			return D3DERR_INVALIDCALL;
		}
		Describe(store, level, out);
		return D3D_OK;
	}

	HRESULT CubeTexture9::GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** out)
	{
		*out = nullptr;
		return level < store.Info().levels && u32(face) < 6 ? Give(SurfaceOf(level, face), out) : D3DERR_INVALIDCALL;
	}

	HRESULT CubeTexture9::LockRect(
		D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags)
	{
		return justvk::LockRect(store, level, face, out, rect, flags);
	}

	HRESULT VolumeTexture9::GetLevelDesc(UINT level, D3DVOLUME_DESC* out)
	{
		if (level >= store.Info().levels)
		{
			return D3DERR_INVALIDCALL;
		}
		const PictureInfo& info = store.Info();
		const Extent extent = info.extent.At(level);
		*out = {info.format, D3DRTYPE_VOLUME, info.usage, info.pool, extent.width, extent.height, extent.depth};
		return D3D_OK;
	}

	PictureStore* StoreOf(IDirect3DBaseTexture9* texture)
	{
		if (!texture)
		{
			return nullptr;
		}
		switch (texture->GetType())
		{
		case D3DRTYPE_CUBETEXTURE:
			return &static_cast<CubeTexture9*>(texture)->store;
		case D3DRTYPE_VOLUMETEXTURE:
			return &static_cast<VolumeTexture9*>(texture)->store;
		default:
			return &static_cast<Texture9*>(texture)->store;
		}
	}

	Living* LivingOf(IDirect3DBaseTexture9* texture)
	{
		if (!texture)
		{
			return nullptr;
		}
		switch (texture->GetType())
		{
		case D3DRTYPE_CUBETEXTURE:
			return static_cast<CubeTexture9*>(texture);
		case D3DRTYPE_VOLUMETEXTURE:
			return static_cast<VolumeTexture9*>(texture);
		default:
			return static_cast<Texture9*>(texture);
		}
	}
} // namespace justvk
