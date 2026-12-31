// A mod out of what GameBanana's list or the app's own has of it.
#pragma once
#include "json.h"
#include "mods/mod.h"

namespace mods
{
	extern NSString* const kInShort; // what the app itself adds to the record

	ModPointer ModOf(NSDictionary* record); // nullptr: there is no mod in it
} // namespace mods
