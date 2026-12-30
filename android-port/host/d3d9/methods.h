// The methods of Direct3D 9 that do more than pass the call on to DXVK; the others are generated (scripts/gen_d3d9.py,
// whose CUSTOM names these). d3d9.cpp puts both in the tables that the game calls through.
//
// They take what Direct3D's own do, but for the objects: self and what is given out are the game's (objects.h).
#pragma once
#include "objects.h"

namespace d3d9
{
	// ---- device.cpp

	i32 Interface9_CreateDevice(
		Object* self, u32 adapter, u32 type, Handle window, u32 flags, D3DPRESENT_PARAMETERS* parameters, Object** out);
	i32 Device9_Reset(Object* self, D3DPRESENT_PARAMETERS* parameters);
	i32 Device9_CreateAdditionalSwapChain(Object* self, D3DPRESENT_PARAMETERS* parameters, Object** out);
	i32 Device9_GetCreationParameters(Object* self, D3DDEVICE_CREATION_PARAMETERS* out);
	i32 Device9_Present(Object* self, const RECT* from, const RECT* to, Handle window, const RGNDATA* changed);
	i32 SwapChain9_GetPresentParameters(Object* self, D3DPRESENT_PARAMETERS* parameters);
	i32 SwapChain9_Present(
		Object* self, const RECT* from, const RECT* to, Handle window, const RGNDATA* changed, u32 flags);

	// ---- buffers.cpp

	i32 VertexBuffer9_Lock(Object* self, u32 at, u32 size, void** out, u32 flags);
	i32 VertexBuffer9_Unlock(Object* self);
	i32 IndexBuffer9_Lock(Object* self, u32 at, u32 size, void** out, u32 flags);
	i32 IndexBuffer9_Unlock(Object* self);

	// ---- textures.cpp: a picture's format

	i32 Interface9_CheckDeviceFormat(
		Object* self, u32 adapter, u32 type, u32 display, u32 usage, u32 resource, u32 format);
	i32 Device9_CreateTexture(
		Object* self, u32 width, u32 height, u32 levels, u32 usage, u32 format, u32 pool, Object** out, Handle* shared);
	i32 Device9_CreateCubeTexture(
		Object* self, u32 edge, u32 levels, u32 usage, u32 format, u32 pool, Object** out, Handle* shared);
	i32 Device9_CreateVolumeTexture(Object* self, u32 width, u32 height, u32 depth, u32 levels, u32 usage, u32 format,
		u32 pool, Object** out, Handle* shared);
	i32 Texture9_GetLevelDesc(Object* self, u32 level, D3DSURFACE_DESC* out);
	i32 CubeTexture9_GetLevelDesc(Object* self, u32 level, D3DSURFACE_DESC* out);
	i32 VolumeTexture9_GetLevelDesc(Object* self, u32 level, D3DVOLUME_DESC* out);
	i32 Surface9_GetDesc(Object* self, D3DSURFACE_DESC* out);
	i32 Volume9_GetDesc(Object* self, D3DVOLUME_DESC* out);
	i32 Texture9_GetSurfaceLevel(Object* self, u32 level, Object** out);
	i32 CubeTexture9_GetCubeMapSurface(Object* self, u32 face, u32 level, Object** out);
	i32 VolumeTexture9_GetVolumeLevel(Object* self, u32 level, Object** out);

	// ---- picture_locks.cpp: writing and reading its pixels

	i32 Texture9_LockRect(Object* self, u32 level, D3DLOCKED_RECT* out, const RECT* rect, u32 flags);
	i32 Texture9_UnlockRect(Object* self, u32 level);
	i32 CubeTexture9_LockRect(Object* self, u32 face, u32 level, D3DLOCKED_RECT* out, const RECT* rect, u32 flags);
	i32 CubeTexture9_UnlockRect(Object* self, u32 face, u32 level);
	i32 Surface9_LockRect(Object* self, D3DLOCKED_RECT* out, const RECT* rect, u32 flags);
	i32 Surface9_UnlockRect(Object* self);
	i32 VolumeTexture9_LockBox(Object* self, u32 level, D3DLOCKED_BOX* out, const D3DBOX* box, u32 flags);
	i32 VolumeTexture9_UnlockBox(Object* self, u32 level);
	i32 Volume9_LockBox(Object* self, D3DLOCKED_BOX* out, const D3DBOX* box, u32 flags);
	i32 Volume9_UnlockBox(Object* self);
} // namespace d3d9
