#include "player_program.h"
#include "art/packs.h"
#include "guest.h"
#include "image/loader.h"
#include "launcher/save_file.h"
#include "program_keys.h"
#define Handle AppleHandle // (as apple.h does; this file is also for the tests on a Mac)
#import <Foundation/Foundation.h>
#undef Handle
#include <CommonCrypto/CommonDigest.h>
#include <cstring>
#include <dlfcn.h>
#include <vector>
#include <zlib.h>

namespace
{
	struct Hole
	{
		u32 inLibrary, inProgram, size;
	};

	// The stretches that were left out, as holes.bin lists them.
	struct Holes
	{
		std::vector<Hole> all;
		u8 sum[CC_SHA256_DIGEST_LENGTH]; // of what is in them, one after the other
	};

	Holes ReadHoles()
	{
		NSString* const path = [NSBundle.mainBundle pathForResource:@"holes" ofType:@"bin"];
		const std::string data = path ? ReadFile(path.fileSystemRepresentation) : "";
		Holes holes;
		u32 count = 0;
		const size_t start = sizeof count + sizeof holes.sum;
		if (data.size() >= start)
		{
			memcpy(&count, data.data(), sizeof count);
			memcpy(holes.sum, &data[sizeof count], sizeof holes.sum);
		}
		if (!count || data.size() != start + count * sizeof(Hole))
		{
			Fatal("holes.bin is not in the app as it should be");
		}
		holes.all.resize(count);
		memcpy(holes.all.data(), &data[start], count * sizeof(Hole));
		return holes;
	}

	bool Fits(const Holes& holes, const std::string& program)
	{
		CC_SHA256_CTX sum;
		CC_SHA256_Init(&sum);
		for (const Hole& hole : holes.all)
		{
			if (u64(hole.inProgram) + hole.size > program.size())
			{
				return false;
			}
			CC_SHA256_Update(&sum, &program[hole.inProgram], hole.size);
		}
		u8 found[CC_SHA256_DIGEST_LENGTH];
		CC_SHA256_Final(found, &sum);
		return !memcmp(found, holes.sum, sizeof found);
	}

	// (the keys of the game's files are in no hole: host/image/program_keys.cpp)
	bool HasKey(const std::string& program, const ProgramKey& key)
	{
		const size_t start = size_t(key.start);
		return program.size() >= start + key.size &&
			   crc32(0, reinterpret_cast<const Bytef*>(&program[start]), key.size) == key.sum;
	}

	art::Bytes g_packKey;
} // namespace

bool FitsGame(const std::string& program)
{
	if (!Fits(ReadHoles(), program) || !HasKey(program, kPackKey) || !HasKey(program, kDatabaseKey))
	{
		return false;
	}
	const auto from = program.begin() + kPackKey.start;
	g_packKey.assign(from, from + kPackKey.size);
	return true;
}

const art::Bytes& PackKey()
{
	return g_packKey;
}

void PutStretchesBack(const std::string& folder)
{
	const Holes holes = ReadHoles();
	const std::string program = ReadFile(folder + "/" + kPlayerProgram);
	if (!Fits(holes, program))
	{
		Fatal("%s is missing, or another one than the app needs", kPlayerProgram);
	}
	Dl_info library;
	if (!dladdr(AddressInGame(), &library))
	{
		Fatal("the game's library is not found");
	}
	size_t bytes = 0;
	for (const Hole& hole : holes.all)
	{
		memcpy(static_cast<u8*>(library.dli_fbase) + hole.inLibrary, &program[hole.inProgram], hole.size);
		bytes += hole.size;
	}
	Log("%zu bytes of the game come out of the player's own program", bytes);
}
