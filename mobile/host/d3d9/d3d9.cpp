// Direct3D 9 for the game, by way of what makes Vulkan of it: our own part (host/justvk), or DXVK, which came before it
// and is still there to choose (SASRT_RENDERER=dxvk). Both are a library of their own with the same way in, and where
// "DXVK" is said in this folder, either is meant. On an iPhone it is our own part for Metal (ios/justmtl), and the other to
// choose is host/justvk by way of MoltenVK (SASRT_RENDERER=justvk).
//
// The game has small objects (objects.h) whose tables of functions lead to the functions here, each of which calls the
// same method of DXVK's object. Most of them are generated (scripts/gen_d3d9.py); those that do more are in methods.h.
// Memory that the game may write to is a copy, written to DXVK's own when it is unlocked.
#include "direct3d.h"
#include "formats.h"
#include "methods.h"
#include "objects.h"
#include "stats.h"
#include "run.h"
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <utility>

u64 (*g_gpuIdleTime)();
u32 (*g_framesOnScreen)();
u32 (*g_measurePasses)(u32 frames);
void (*g_showEvery)(u32 milliseconds);
void (*g_showEachFrame)(bool isWanted);
static u32 (*g_blendsTwo)();
static u32 (*g_hangsOnMarks)();

namespace d3d9
{
	namespace
	{
		// ---- the methods that every object has

		template <class Interface>
		i32 Custom_QueryInterface(Object* self, const GUID&, Object** out)
		{
			Host<Interface>(self)->AddRef();
			*out = self;
			return 0;
		}

		template <class Interface>
		u32 Custom_AddRef(Object* self)
		{
			return u32(Host<Interface>(self)->AddRef());
		}

		template <class Interface>
		u32 Custom_Release(Object* self)
		{
			static Stat stat("Release");
			Timer timer(stat);
			// Locked until it is forgotten: another thread can make a new object that gets the same address.
			std::lock_guard<std::mutex> hold(g_objectLock);
			const u32 left = u32(Host<Interface>(self)->Release());
			if (!left)
			{
				Forget(self);
			}
			return left;
		}

		// For methods that the game doesn't use. kNumber: 1000 for each interface and the place in its table.
		template <int kNumber>
		u32 NotUsed()
		{
			static bool isTold;
			if (!isTold)
			{
				isTold = true;
				Log("NOT AVAILABLE: Direct3D method %d", kNumber);
			}
			return u32(D3DERR_INVALIDCALL);
		}

#include "d3d9_thunks.inl" // the other methods, and the table of each interface

		// ---- starting the renderer

		// What it is set to by the environment. Of DXVK's options in DXVK_CONFIG the later ones win, so that those
		// given from outside can change these.
		void Configure()
		{
			std::string options = "d3d9.useFP16 = True;" // half precision where the shaders ask for it
								  "d3d9.dpiAware = False;"
								  // the buffers that change are written whole and in order, as uncached memory wants;
								  // DXVK's own profile for this game says otherwise
								  "d3d9.cachedWriteOnlyBuffers = False";
			if (const char* const given = getenv("DXVK_CONFIG"))
			{
				options += std::string(";") + given;
			}
			setenv("DXVK_CONFIG", options.c_str(), 1);
			setenv("DXVK_LOG_PATH", "none", 0);
			// for the programs of the video chip, which each driver makes in its own way
			const char* const cache = getenv("SASRT_DRIVER") ? "/../cache_player_driver" : "/../cache";
			setenv("XDG_CACHE_HOME", (g_saveFolder + cache).c_str(), 0);
			setenv("HOME", g_saveFolder.c_str(), 0);
		}

		// nullptr: it isn't there, or there is no video chip that it can use.
		IDirect3D9* OpenRenderer(const char* name)
		{
			const char* const folder = getenv("SASRT_LIBRARIES"); // (for a run without the app)
			void* const library = dlopen(folder ? (std::string(folder) + "/" + name).c_str() : name, RTLD_NOW);
			if (!library)
			{
				Log("%s: %s", name, dlerror());
				return nullptr;
			}
			g_gpuIdleTime = (u64 (*)())dlsym(library, "SasrtGpuIdle");
			g_framesOnScreen = (u32 (*)())dlsym(library, "SasrtFramesShown");
			g_measurePasses = (u32 (*)(u32))dlsym(library, "SasrtMeasurePasses");
			g_showEvery = (void (*)(u32))dlsym(library, "SasrtShowEvery");
			g_showEachFrame = (void (*)(bool))dlsym(library, "SasrtShowEachFrame");
			g_blendsTwo = (u32 (*)())dlsym(library, "SasrtBlendsTwo");
			g_hangsOnMarks = (u32 (*)())dlsym(library, "SasrtHangsOnMarks");
			if (void* const vulkan = HostVulkan())
			{
				((void (*)(void*))dlsym(library, "SasrtUseVulkan"))(vulkan);
			}
			const auto create = (IDirect3D9 * (*)(UINT)) dlsym(library, "Direct3DCreate9");
			IDirect3D9* const direct3D = create(D3D_SDK_VERSION);
			const UINT adapters = direct3D ? direct3D->GetAdapterCount() : 0;
			Log("%s: %u adapters", name, adapters);
			return adapters ? direct3D : nullptr;
		}

		Object* Create(u32)
		{
			g_isCounting = getenv("SASRT_D3D_STATS") != nullptr;
			IDirect3D9* const direct3D = OpenDirect3D();
			if (!direct3D)
			{
				return nullptr;
			}
			ChooseDxtStorage(direct3D);
			return Wrap(direct3D);
		}

		// Whether the video chip takes programs that blend by a second colour of their own: 0 no, 1 yes, 2 not known
		// before one has been made, 3 no, and it hung with the light drawn at once (android/dxvk/vk_compat.h).
		u32 h_BlendsTwo()
		{
			return g_blendsTwo ? g_blendsTwo() : 0;
		}

		u32 h_HangsOnMarks()
		{
			return HangsOnMarks();
		}

		const Export direct3D9[] = {
			{"Direct3DCreate9", (void*)&Create},
			{"h_BlendsTwo", (void*)&h_BlendsTwo},
			{"h_HangsOnMarks", (void*)&h_HangsOnMarks},
		};
		EXPORTS(direct3D9);
	} // namespace

	void* const* const g_functionTables[kKinds] = {D3D9_TABLES};

	IDirect3D9* OpenDirect3D()
	{
		Configure();
#ifdef __APPLE__
		const char *first = "libjustmtl.dylib", *second = "libjustvk.dylib"; // (the second goes by way of MoltenVK)
		const char* const kOther = "justvk";
#else
		const char *first = "libjustvk.so", *second = "libdxvk_d3d9.so";
		const char* const kOther = "dxvk";
#endif
		const char* const asked = getenv("SASRT_RENDERER");
		if (asked && !strcmp(asked, kOther))
		{
			std::swap(first, second);
		}
		IDirect3D9* const direct3D = OpenRenderer(first);
		return direct3D ? direct3D : OpenRenderer(second);
	}

	bool HangsOnMarks()
	{
		return g_hangsOnMarks && g_hangsOnMarks();
	}
} // namespace d3d9
