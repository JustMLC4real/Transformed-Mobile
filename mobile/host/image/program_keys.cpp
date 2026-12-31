// The game's files are scrambled with two keys. The port comes without them: they are in the player's own PC program, at a
// fixed place (scripts/program_keys.py), and go from there into the game's library each time that it is loaded.
#include "loader.h"
#include "program_keys.h"
#include "../guest/include/GameImage.h"
#include <cstdio>
#include <zlib.h>

namespace
{
	const char* const kProgram = "/ASN_App_PcDx9_Final.exe";

	bool ReadKey(FILE* program, const ProgramKey& key, unsigned char* target)
	{
		return !fseek(program, long(key.start), SEEK_SET) && fread(target, 1, key.size, program) == key.size &&
			crc32(0, target, key.size) == key.sum;
	}
} // namespace

void FillGameKeys(const GameImage& image)
{
	const std::string path = g_gameFolder + kProgram;
	FILE* const program = fopen(path.c_str(), "rb");
	if (!program)
	{
		Fatal("the PC version's program is not there: %s", path.c_str());
	}
	const bool isRight = ReadKey(program, kPackKey, image.packKey) && ReadKey(program, kDatabaseKey, image.databaseKey);
	fclose(program);
	if (!isRight)
	{
		Fatal("this is not the PC version's program that the port knows, or it is damaged: %s", path.c_str());
	}
}
