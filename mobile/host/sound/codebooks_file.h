// Vorbis's code books, which Wwise keeps in the game's program (the decoder is linked into it).
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace sound
{
	// From the first of these files that has them: the books.bin that the app makes, or the PC version's program
	// (.exe). Gives what CodebookSet::Use wants; empty when none has them.
	std::vector<uint8_t> ReadCodebooks(std::initializer_list<std::string> paths);
} // namespace sound
