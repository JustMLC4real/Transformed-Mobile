// The game's variables as they are when its library is just loaded, so that it can start anew: a library that has variables for
// each thread can't be taken out of the memory and loaded again.
#include "guest.h"
#include "loader.h"
#include "next_game.h"
#include <cstring>
#include <vector>

#ifdef __APPLE__

#include <dlfcn.h>
#include <mach-o/getsect.h>
#include <mach-o/loader.h>

namespace
{
	std::vector<u8> g_kept;
	u8* g_variables;
} // namespace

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
}

#else

// (on Android the game has a process of its own)
void KeepGameMemory() {}

void PutGameMemoryBack() {}

#endif
