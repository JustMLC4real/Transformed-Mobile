// Looks at the player's files and takes them as the iOS app does, without a device; files_test.py builds and runs it.
//
// files_test <folder of the app> <what is chosen> [another] [--delete]
#include "guest.h"
#include "ios/files/disk.h"
#include "ios/files/game_files.h"
#include "ios/menu/words.h"
#include "image/loader.h"
#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

// What the app has elsewhere.

double Seconds()
{
	static const auto s_start = std::chrono::steady_clock::now();
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - s_start).count();
}

void Log(const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	printf("  log: ");
	vprintf(format, arguments);
	printf("\n");
	va_end(arguments);
}

void Fatal(const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	vprintf(format, arguments);
	va_end(arguments);
	exit(3);
}

std::string ReadFile(const std::string& path)
{
	std::ifstream file(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

const void* AddressInGame()
{
	return nullptr;
}

int main(int count, char** words)
{
	const std::string app = words[1], documents = app + "/Documents", own = app + "/own";
	std::filesystem::create_directories(documents);
	std::filesystem::create_directories(own);
	menu::ChooseLanguage(0);
	files::GameFiles game(documents, own);
	printf("at first: complete %d, ready %d, wrong: %s\n", game.IsComplete(), game.IsReady(), game.Problem().c_str());
	for (int i = 2; i < count; ++i)
	{
		const std::string chosen = words[i];
		if (chosen == "--delete")
		{
			game.deletesCopies = true;
			continue;
		}
		const double start = Seconds();
		const std::string problem = game.Look(chosen, std::filesystem::is_directory(chosen), nullptr);
		printf("looked in %.2f s: PC %d, iOS %d, can copy %d, wrong: %s\n", Seconds() - start, game.IsPcChosen(),
			game.IsIosChosen(), game.CanCopy(), problem.c_str());
	}
	game.LookForPutThere();
	printf("chosen: PC %d, iOS %d\n", game.IsPcChosen(), game.IsIosChosen());
	if (!game.CanCopy() && !game.IsComplete())
	{
		return 1;
	}
	std::string last;
	const double start = Seconds();
	const files::Progress progress = {
		[&](const std::string& what, int64_t bytes, int64_t of)
		{
			if (what != last)
			{
				printf("%7.2f  %s  %lld of %lld MB\n", Seconds() - start, what.c_str(), bytes >> 20, of >> 20);
				last = what;
			}
		},
		[&] { printf("%7.2f  THE LOOK\n", Seconds() - start); },
		[&] { printf("%7.2f  THE SOUND\n", Seconds() - start); }};
	const std::string problem = game.Take(progress);
	printf("taken in %.2f s: complete %d, ready %d, wrong: %s\n", Seconds() - start, game.IsComplete(), game.IsReady(),
		problem.c_str());
	return problem.empty() && game.IsReady() ? 0 : 1;
}
