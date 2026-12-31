// Direct3D's buffers, textures and surfaces.
#pragma once
#include "counted.h"
#include "picture.h"
#include <atomic>
#include <memory>
#include <vector>

namespace justvk
{
	class Device9;

	// What every resource has, and the game doesn't use.
	template <class Interface>
	class Resource9 : public Counted<Interface>
	{
	public:
		Resource9(Device9* device, D3DRESOURCETYPE type) : m_device(device), m_type(type) {}

		HRESULT GetDevice(IDirect3DDevice9** out) override;

		HRESULT SetPrivateData(REFGUID, const void*, DWORD, DWORD) override { return D3D_OK; }

		HRESULT GetPrivateData(REFGUID, void*, DWORD*) override { return D3DERR_NOTFOUND; }

		HRESULT FreePrivateData(REFGUID) override { return D3DERR_NOTFOUND; }

	protected:
		Device9* const m_device;
		const D3DRESOURCETYPE m_type;
	};

	template <class Interface>
	class NamedResource9 : public Resource9<Interface>
	{
	public:
		using Resource9<Interface>::Resource9;

		DWORD SetPriority(DWORD) override { return 0; }

		DWORD GetPriority() override { return 0; }

		void PreLoad() override {}

		D3DRESOURCETYPE GetType() override { return this->m_type; }
	};

	// ---- vertices and indices

	class BufferStore
	{
	public:
		BufferStore(u32 size, DWORD usage) : m_size(size), m_usage(usage) {}

		~BufferStore();

		// S_FALSE: it is locked, and nothing was in it yet (host/d3d9/buffers.cpp).
		HRESULT Lock(u32 at, void** out, DWORD flags);

		u32 Size() const { return m_size; }

		const Room& GetRoom() const { return m_room; }

		u64 lastBatch = 0; // that draws from it

		// Another number each time that the game wrote something, and never one that another buffer had.
		u32 Writing() const { return m_writing.load(std::memory_order_acquire); }

	protected:
		void NoteWriting();

		const u32 m_size;
		const DWORD m_usage;

	private:
		// Memory that was written over with something new, while the chip still read the old.
		struct Old
		{
			Room room;
			u64 batch;
		};

		void TakeOther(bool isCopied);

		Room m_room = {};
		std::vector<Old> m_old;
		std::atomic<u32> m_writing{0};
	};

	class VertexBuffer9 final : public NamedResource9<IDirect3DVertexBuffer9>, public BufferStore
	{
	public:
		VertexBuffer9(Device9* device, u32 size, DWORD usage, DWORD fvf, D3DPOOL pool)
			: NamedResource9(device, D3DRTYPE_VERTEXBUFFER), BufferStore(size, usage), m_fvf(fvf), m_pool(pool)
		{
		}

		HRESULT Lock(UINT at, UINT, void** out, DWORD flags) override { return BufferStore::Lock(at, out, flags); }

		HRESULT Unlock() override
		{
			NoteWriting();
			return D3D_OK;
		}

		HRESULT GetDesc(D3DVERTEXBUFFER_DESC* out) override
		{
			*out = {D3DFMT_VERTEXDATA, D3DRTYPE_VERTEXBUFFER, m_usage, m_pool, m_size, m_fvf};
			return D3D_OK;
		}

	private:
		const DWORD m_fvf;
		const D3DPOOL m_pool;
	};

	class IndexBuffer9 final : public NamedResource9<IDirect3DIndexBuffer9>, public BufferStore
	{
	public:
		IndexBuffer9(Device9* device, u32 size, DWORD usage, D3DFORMAT format, D3DPOOL pool)
			: NamedResource9(device, D3DRTYPE_INDEXBUFFER), BufferStore(size, usage), m_format(format), m_pool(pool)
		{
		}

		HRESULT Lock(UINT at, UINT, void** out, DWORD flags) override { return BufferStore::Lock(at, out, flags); }

		HRESULT Unlock() override
		{
			NoteWriting();
			return D3D_OK;
		}

		HRESULT GetDesc(D3DINDEXBUFFER_DESC* out) override
		{
			*out = {m_format, D3DRTYPE_INDEXBUFFER, m_usage, m_pool, m_size};
			return D3D_OK;
		}

		IndexType Type() const { return m_format == D3DFMT_INDEX32 ? kIndex32 : kIndex16; }

	private:
		const D3DFORMAT m_format;
		const D3DPOOL m_pool;
	};

	// ---- pictures

	struct PictureInfo
	{
		D3DFORMAT format;
		Kind kind;
		Extent extent;
		u32 levels;
		DWORD usage;
		D3DPOOL pool;
	};

	// The pixels of a texture or a surface: in the graphics chip's memory, or in the game's when it asks for that.
	class PictureStore
	{
	public:
		explicit PictureStore(const PictureInfo& info);
		~PictureStore();
		PictureStore(const PictureStore&) = delete;

		// Whether Direct3D's picture can be made here at all.
		static bool IsPossible(const PictureInfo& info);

		const PictureInfo& Info() const { return m_info; }

		const Format& GetFormat() const { return m_format; }

		u32 Layers() const { return m_info.kind == Kind::kCube ? 6 : 1; }

		// nullptr: it is in the game's own memory.
		Picture* GetPicture() const { return m_shown ? m_shown : m_picture.get(); }

		// The window's own picture stands in for it, until this is called with nullptr (Screen).
		void ShowInstead(Picture* picture) { m_shown = picture; }

		// box: nullptr for all of the level. S_FALSE: it is locked, and nothing was in it yet
		// (host/d3d9/picture_locks.cpp).
		HRESULT Lock(u32 level, u32 layer, D3DLOCKED_BOX* out, const D3DBOX* box, DWORD flags);
		HRESULT Unlock(u32 level, u32 layer);

		// Fills this from one in the game's memory with the same levels.
		void Fill(PictureStore& from);
		// Gets one level of a picture that was drawn to, into this one in the game's memory. It is there when it is
		// locked.
		void ReadBack(Picture& from, u32 level, u32 layer);

	private:
		// One level of one side.
		struct Part
		{
			std::vector<u8> pixels; // in the game's memory
			Room room;              // while it is locked, or what the chip is still to bring
			D3DBOX box;
			u64 batch; // that brings it; 0: nothing comes
			bool isLocked, isReadOnly, isFilled;
		};

		Part& Find(u32 level, u32 layer) { return m_parts[layer * m_info.levels + level]; }

		D3DBOX WholeOf(u32 level) const;
		u32 PitchOf(u32 width) const;
		u64 SizeOf(const D3DBOX& box) const;
		void Copy(const Room& room, const D3DBOX& box, u32 level, u32 layer);
		void Bring(Part& part, u32 level);
		Room ReadNow(Picture& picture, const D3DBOX& box, u32 level, u32 layer);

		const PictureInfo m_info;
		const Format& m_format;
		std::unique_ptr<Picture> m_picture;
		Picture* m_shown = nullptr;
		std::vector<Part> m_parts;
	};

	class Surface9 final : public NamedResource9<IDirect3DSurface9>
	{
	public:
		// Of a texture, which lives as long as this does; or, with no owner, of a store that is its own.
		Surface9(Device9* device, Living* owner, PictureStore* store, u32 level, u32 layer);

		// (a texture and its surfaces live together)
		void Hold() override { m_owner ? m_owner->Hold() : Living::Hold(); }

		void Drop() override { m_owner ? m_owner->Drop() : Living::Drop(); }

		HRESULT GetContainer(REFIID, void** out) override
		{
			*out = nullptr;
			return E_NOINTERFACE;
		}

		HRESULT GetDesc(D3DSURFACE_DESC* out) override;
		HRESULT LockRect(D3DLOCKED_RECT* out, const RECT* rect, DWORD flags) override;
		HRESULT UnlockRect() override;

		HRESULT GetDC(HDC*) override { return D3DERR_INVALIDCALL; }

		HRESULT ReleaseDC(HDC) override { return D3DERR_INVALIDCALL; }

		PictureStore& Store() const { return *m_store; }

		Picture* GetPicture() const { return m_store->GetPicture(); }

		u32 Level() const { return m_level; }

		u32 Layer() const { return m_layer; }

		Extent GetExtent() const { return m_store->Info().extent.At(m_level); }

	private:
		Living* const m_owner;
		std::unique_ptr<PictureStore> m_own;
		PictureStore* const m_store;
		const u32 m_level, m_layer;
	};

	template <class Interface>
	class BaseTexture9 : public NamedResource9<Interface>
	{
	public:
		BaseTexture9(Device9* device, D3DRESOURCETYPE type, const PictureInfo& info)
			: NamedResource9<Interface>(device, type), store(info)
		{
		}

		DWORD SetLOD(DWORD) override { return 0; }

		DWORD GetLOD() override { return 0; }

		DWORD GetLevelCount() override { return store.Info().levels; }

		HRESULT SetAutoGenFilterType(D3DTEXTUREFILTERTYPE) override { return D3D_OK; }

		D3DTEXTUREFILTERTYPE GetAutoGenFilterType() override { return D3DTEXF_LINEAR; }

		void GenerateMipSubLevels() override {}

		PictureStore store;

	protected:
		Surface9* SurfaceOf(u32 level, u32 layer)
		{
			Guard guard(g_deviceLock);
			m_surfaces.resize(store.Info().levels * store.Layers());
			std::unique_ptr<Surface9>& surface = m_surfaces[layer * store.Info().levels + level];
			if (!surface)
			{
				surface = std::make_unique<Surface9>(this->m_device, this, &store, level, layer);
			}
			return surface.get();
		}

	private:
		std::vector<std::unique_ptr<Surface9>> m_surfaces;
	};

	void Describe(const PictureStore& store, u32 level, D3DSURFACE_DESC* out);
	HRESULT LockRect(PictureStore& store, u32 level, u32 layer, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags);

	class Texture9 final : public BaseTexture9<IDirect3DTexture9>
	{
	public:
		Texture9(Device9* device, const PictureInfo& info) : BaseTexture9(device, D3DRTYPE_TEXTURE, info) {}

		HRESULT GetLevelDesc(UINT level, D3DSURFACE_DESC* out) override;
		HRESULT GetSurfaceLevel(UINT level, IDirect3DSurface9** out) override;
		HRESULT LockRect(UINT level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags) override;

		HRESULT UnlockRect(UINT level) override { return store.Unlock(level, 0); }

		HRESULT AddDirtyRect(const RECT*) override { return D3D_OK; }
	};

	class CubeTexture9 final : public BaseTexture9<IDirect3DCubeTexture9>
	{
	public:
		CubeTexture9(Device9* device, const PictureInfo& info) : BaseTexture9(device, D3DRTYPE_CUBETEXTURE, info) {}

		HRESULT GetLevelDesc(UINT level, D3DSURFACE_DESC* out) override;
		HRESULT GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** out) override;
		HRESULT LockRect(
			D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags) override;

		HRESULT UnlockRect(D3DCUBEMAP_FACES face, UINT level) override { return store.Unlock(level, face); }

		HRESULT AddDirtyRect(D3DCUBEMAP_FACES, const RECT*) override { return D3D_OK; }
	};

	class VolumeTexture9 final : public BaseTexture9<IDirect3DVolumeTexture9>
	{
	public:
		VolumeTexture9(Device9* device, const PictureInfo& info) : BaseTexture9(device, D3DRTYPE_VOLUMETEXTURE, info) {}

		HRESULT GetLevelDesc(UINT level, D3DVOLUME_DESC* out) override;

		// (the game only writes whole boxes)
		HRESULT GetVolumeLevel(UINT, IDirect3DVolume9** out) override
		{
			*out = nullptr;
			return D3DERR_INVALIDCALL;
		}

		HRESULT LockBox(UINT level, D3DLOCKED_BOX* out, const D3DBOX* box, DWORD flags) override
		{
			return level < store.Info().levels ? store.Lock(level, 0, out, box, flags) : D3DERR_INVALIDCALL;
		}

		HRESULT UnlockBox(UINT level) override { return store.Unlock(level, 0); }

		HRESULT AddDirtyBox(const D3DBOX*) override { return D3D_OK; }
	};

	// The pixels of any kind of texture, and what keeps it alive. (Direct3D's own interface tells only its kind.)
	PictureStore* StoreOf(IDirect3DBaseTexture9* texture);
	Living* LivingOf(IDirect3DBaseTexture9* texture);
} // namespace justvk
