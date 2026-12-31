#include "launcher/game_files.h"
#include "guest.h"
#include "menu/words.h"
#include "player_program.h"
#include <vector>

namespace
{
	NSString* Documents()
	{
		return NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
	}

	bool HasGame(NSString* folder)
	{
		return [NSFileManager.defaultManager fileExistsAtPath:[folder stringByAppendingPathComponent:@"Data/GameAssets.toc"]];
	}

	// The folder itself, or one in it.
	NSString* GameIn(NSString* folder)
	{
		if (HasGame(folder))
		{
			return folder;
		}
		for (NSString* name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:folder error:nil])
		{
			NSString* const inner = [folder stringByAppendingPathComponent:name];
			if (HasGame(inner))
			{
				return inner;
			}
		}
		return nil;
	}

	struct Wanted
	{
		NSString *from, *to;
		int64_t size;
	};

	int64_t SizeOf(NSString* path)
	{
		return int64_t([NSFileManager.defaultManager attributesOfItemAtPath:path error:nil].fileSize);
	}

	// Every file of the game that isn't there yet, the one that a complete game is known by at the end.
	std::vector<Wanted> FindMissing(NSString* from, NSString* to)
	{
		std::vector<Wanted> missing;
		NSString* const data = [from stringByAppendingPathComponent:@"Data"];
		for (NSString* name in [NSFileManager.defaultManager enumeratorAtPath:data])
		{
			NSString* const source = [data stringByAppendingPathComponent:name];
			NSString* const target = [[to stringByAppendingPathComponent:@"Data"] stringByAppendingPathComponent:name];
			BOOL isFolder = NO;
			[NSFileManager.defaultManager fileExistsAtPath:source isDirectory:&isFolder];
			if (!isFolder && SizeOf(source) != SizeOf(target))
			{
				missing.push_back({source, target, SizeOf(source)});
			}
		}
		// (its program has a part of the game in it, the code books of the music, and the game's icon)
		NSString* const program = @(kPlayerProgram);
		NSString* const source = [from stringByAppendingPathComponent:program];
		NSString* const target = [to stringByAppendingPathComponent:program];
		if (SizeOf(source) != SizeOf(target) && SizeOf(source))
		{
			missing.push_back({source, target, SizeOf(source)});
		}
		std::stable_partition(missing.begin(), missing.end(),
			[](const Wanted& file) { return ![file.to.lastPathComponent isEqualToString:@"GameAssets.toc"]; });
		return missing;
	}

	// (on the same disk iOS makes this at once, and it takes no room)
	NSError* Copy(const Wanted& file)
	{
		NSFileManager* const manager = NSFileManager.defaultManager;
		NSError* error = nil;
		[manager createDirectoryAtPath:file.to.stringByDeletingLastPathComponent
			withIntermediateDirectories:YES
							 attributes:nil
								  error:nil];
		[manager removeItemAtPath:file.to error:nil];
		return [manager copyItemAtPath:file.from toPath:file.to error:&error] ? nil : error;
	}

	std::string CopyAll(NSString* chosen, const std::function<void(int64_t, int64_t)>& told)
	{
		NSString* const from = GameIn(chosen);
		if (!from)
		{
			return menu::Say("This is not the PC version or the iOS version of Sonic & All-Stars Racing Transformed.");
		}
		NSString* const to = FindGame() ?: [Documents() stringByAppendingPathComponent:@"SASRT-PC"];
		const std::string problem = GameProblem(from);
		if (!problem.empty())
		{
			return problem;
		}
		const std::vector<Wanted> missing = FindMissing(from, to);
		int64_t all = 0, done = 0;
		for (const Wanted& file : missing)
		{
			all += file.size;
		}
		for (const Wanted& file : missing)
		{
			dispatch_async(dispatch_get_main_queue(), ^{ told(done, all); });
			if (NSError* const error = Copy(file))
			{
				return menu::Say("That did not work: %s", {error.localizedDescription.UTF8String ?: ""});
			}
			done += file.size;
		}
		Log("the PC version: %zu files taken, %lld MB", missing.size(), all >> 20);
		return "";
	}
} // namespace

NSString* FindGame()
{
	return GameIn(Documents());
}

std::string GameProblem(NSString* game)
{
	if (!SizeOf([game stringByAppendingPathComponent:@(kPlayerProgram)]))
	{
		return menu::Say("This PC version is not complete: %s is missing or cut off.", {kPlayerProgram});
	}
	return FitsGame(game.fileSystemRepresentation)
			   ? ""
			   : menu::Say("%s is another one than the app needs. Let Steam verify the files of the game, and choose it again.",
					 {kPlayerProgram});
}

void TakeGame(NSURL* from, std::function<void(int64_t, int64_t)> told, std::function<void(const std::string&)> done)
{
	const bool isGuarded = [from startAccessingSecurityScopedResource];
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		const std::string problem = CopyAll(from.path, told);
		if (isGuarded)
		{
			[from stopAccessingSecurityScopedResource];
		}
		dispatch_async(dispatch_get_main_queue(), ^{ done(problem); });
	});
}
