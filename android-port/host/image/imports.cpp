// The functions that the host offers to the game, by name.
#include "guest.h"
#include <unordered_map>

namespace
{
	// (made when the first list comes, as those are made before main in any order)
	std::unordered_map<std::string, void*>& Functions()
	{
		static std::unordered_map<std::string, void*> functions;
		return functions;
	}
} // namespace

ExportList::ExportList(const Export* list, size_t count)
{
	for (size_t i = 0; i < count; ++i)
	{
		Functions()[list[i].name] = list[i].address;
	}
}

void* HostFunction(const char* name)
{
	const auto found = Functions().find(name);
	return found == Functions().end() ? nullptr : found->second;
}
