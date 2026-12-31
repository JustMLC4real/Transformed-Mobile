#include "objects.h"
#include "next_game.h"
#include "picture_locks.h"
#include "small_pictures.h"
#include <algorithm>
#include <cstdlib>
#include <unordered_map>

namespace d3d9
{
	std::mutex g_objectLock;

	namespace
	{
		std::unordered_map<void*, Object*> g_objects; // by DXVK's object

		void FreeContents(Object* object)
		{
			free(object->buffer.copy);
			delete object->pictureLocks;
		}
	} // namespace

	Object* WrapAs(void* host, int kind, bool isNew)
	{
		if (!host)
		{
			return nullptr;
		}
		std::lock_guard<std::mutex> hold(g_objectLock);
		Object*& object = g_objects[host];
		if (object && object->kind == kind && !isNew)
		{
			return object;
		}
		// A texture that went away took its surfaces with it, without a word: something else can have got their place.
		if (object)
		{
			FreeContents(object);
			if (object->kind != kind)
			{
				object = nullptr;
			}
		}
		if (!object)
		{
			object = new Object;
		}
		*object = {};
		object->functions = g_functionTables[kind];
		object->kind = kind;
		object->host = host;
		return object;
	}

	template <>
	Object* Wrap(IDirect3DBaseTexture9* texture, bool)
	{
		if (!texture)
		{
			return nullptr;
		}
		switch (texture->GetType())
		{
		case D3DRTYPE_CUBETEXTURE:
			return WrapAs(texture, kCubeTexture9, false);
		case D3DRTYPE_VOLUMETEXTURE:
			return WrapAs(texture, kVolumeTexture9, false);
		default:
			return WrapAs(texture, kTexture9, false);
		}
	}

	void Forget(Object* object)
	{
		const auto found = g_objects.find(object->host);
		if (found == g_objects.end() || found->second != object)
		{
			return;
		}
		g_objects.erase(found);
		FreeContents(object);
		delete object;
	}
} // namespace d3d9

// The game's references are counted apart from what the renderer itself uses, so the last one is found by its count. What was made
// comes before the device that made it.
void DropGameObjects()
{
	using namespace d3d9;
	ForgetSmallPictures();
	std::vector<Object*> objects;
	{
		std::lock_guard<std::mutex> hold(g_objectLock);
		for (const auto& [host, object] : g_objects)
		{
			objects.push_back(object);
		}
		g_objects.clear();
	}
	const auto turnOf = [](const Object* object)
	{
		switch (object->kind)
		{
		case kSurface9: // (while the pictures that they are parts of are there)
			return 0;
		case kDevice9:
			return 2;
		case kInterface9:
			return 3;
		default:
			return 1;
		}
	};
	std::stable_sort(
		objects.begin(), objects.end(), [&](const Object* a, const Object* b) { return turnOf(a) < turnOf(b); });
	for (Object* const object : objects)
	{
		while (static_cast<IUnknown*>(object->host)->Release())
		{
		}
		FreeContents(object);
		delete object;
	}
	Log("Direct3D: %zu objects dropped", objects.size());
}
