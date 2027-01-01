// What the game leaves in the memory, so that it can start anew: its variables, put back as they were when its library was just
// loaded (one that has variables for each thread can't be taken out and loaded again), and what it asked of C's own functions. It
// counts on Windows to take that back when it ends: some 60 MB, after one race.
#include "guest.h"
#include "loader.h"
#include "next_game.h"
#include <cerrno>
#include <cstring>
#include <vector>

#ifdef __APPLE__

#include <dlfcn.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <malloc/malloc.h>

namespace
{
	std::vector<u8> g_kept;
	u8* g_variables;
	malloc_zone_t* g_heap; // for the game alone

	void* C_malloc(size_t size)
	{
		return malloc_zone_malloc(g_heap, size);
	}

	void* C_calloc(size_t count, size_t size)
	{
		return malloc_zone_calloc(g_heap, count, size);
	}

	int C_posix_memalign(void** out, size_t alignment, size_t size)
	{
		void* const memory = malloc_zone_memalign(g_heap, alignment, size);
		if (!memory)
		{
			return ENOMEM;
		}
		*out = memory;
		return 0;
	}

	// (iOS' own free sees by itself which heap something is of)
	const Export gameHeap[] = {
		{"malloc", (void*)&C_malloc},
		{"calloc", (void*)&C_calloc},
		{"posix_memalign", (void*)&C_posix_memalign},
	};
	EXPORTS(gameHeap);
} // namespace

void MakeGameHeap()
{
	g_heap = malloc_create_zone(0, 0);
	malloc_set_zone_name(g_heap, "game");
}

void KeepGameMemory()
{
	Dl_info library;
	unsigned long size = 0;
	if (!dladdr(AddressInGame(), &library) ||
		!(g_variables = getsegmentdata(static_cast<const mach_header_64*>(library.dli_fbase), "__DATA", &size)))
	{
		Fatal("the game's variables are not found");
	}
	g_kept.assign(g_variables, g_variables + size);
}

void PutGameMemoryBack()
{
	memcpy(g_variables, g_kept.data(), g_kept.size());
	malloc_destroy_zone(g_heap);
	MakeGameHeap();
}

#else

// (on Android the game has a process of its own)
void MakeGameHeap() {}

void KeepGameMemory() {}

void PutGameMemoryBack() {}

#endif
