// The names of the game's functions, for the log and the crash report: from the list that link_guest.py makes beside
// the library, which has none itself. Without that list a place in the game is told by its number.
#include "guest.h"
#include "loader.h"
#include <algorithm>
#include <dlfcn.h>
#include <vector>

namespace
{
	struct Function
	{
		u64 start, size; // from the library's start
		std::string name;
	};

	std::vector<Function> g_functions; // in the order of their places
	const void* g_libraryStart;
} // namespace

size_t ReadFunctionNames(const void* address, const char* mapPath)
{
	Dl_info library;
	if (dladdr(address, &library))
	{
		g_libraryStart = library.dli_fbase;
	}
	FILE* const file = mapPath ? fopen(mapPath, "r") : nullptr;
	if (!file)
	{
		return 0;
	}
	char line[2048], name[1800];
	while (fgets(line, sizeof line, file))
	{
		unsigned long long start, size;
		if (sscanf(line, "%llx %llx %1799[^\n]", &start, &size, name) == 3)
		{
			g_functions.push_back({start, size, name});
		}
	}
	fclose(file);
	return g_functions.size();
}

const char* FunctionName(const void* address, char* out, size_t size)
{
	Dl_info library;
	if (!dladdr(address, &library) || !library.dli_fbase)
	{
		snprintf(out, size, "%p", address);
		return out;
	}
	const u64 place = u64(address) - u64(library.dli_fbase);
	if (library.dli_fbase == g_libraryStart)
	{
		const auto next = std::upper_bound(g_functions.begin(), g_functions.end(), place,
			[](u64 wanted, const Function& function) { return wanted < function.start; });
		if (next != g_functions.begin() && place < std::prev(next)->start + std::prev(next)->size)
		{
			const Function& function = *std::prev(next);
			snprintf(out, size, "%s+%llx", function.name.c_str(), (unsigned long long)(place - function.start));
			return out;
		}
	}
	const char* const path = library.dli_fname ? library.dli_fname : "?";
	const char* const slash = strrchr(path, '/');
	snprintf(out, size, "%s+%llx", slash ? slash + 1 : path, (unsigned long long)place);
	return out;
}
