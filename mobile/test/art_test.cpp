// Runs what the app makes out of the game's files (host/art) by itself; art_test.py builds this and checks the outcome.
//   art_test <Data folder> <folder with the .sip files> <folder to write in, with a folder menu>
//   art_test buttons <folder with the .sip files> <folder to write in>
//   art_test ios_buttons <folder with the .sip files> <folder to write in>
//   art_test windows_buttons <Data folder> <folder to write in>
//   art_test deflate64 <offset> <size> < file > unpacked
#include "../host/art/art.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <unistd.h>

template <class Work>
static void Time(const char* what, Work work)
{
	const auto start = std::chrono::steady_clock::now();
	work();
	const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
	fprintf(stderr, "%s: %.2f s\n", what, took.count());
}

int main(int count, char** arguments)
{
	if (count != 4)
	{
		return 2;
	}
	const std::string first = arguments[1], second = arguments[2], third = arguments[3];
	try
	{
		if (first == "deflate64")
		{
			Time("deflate64",
				[&] { art::UnpackDeflate64(STDIN_FILENO, atoll(arguments[2]), atoll(arguments[3]), STDOUT_FILENO); });
			return 0;
		}
		if (first == "buttons")
		{
			Time("the test's buttons", [&] { art::MakeTestButtons(second, third); });
			return 0;
		}
		if (first == "ios_buttons")
		{
			Time("the iOS buttons", [&] { art::MakeIosButtonPictures(second, third); });
			return 0;
		}
		if (first == "windows_buttons")
		{
			Time("the Windows buttons", [&] { art::MakeWindowsButtonPictures(second, third); });
			return 0;
		}
		Time("start screen", [&] { art::MakeStartScreen(first, third + "/menu"); });
		Time("touch screens", [&] { art::MakeTouchScreens(first, second, third); });
	}
	catch (const std::exception& error)
	{
		fprintf(stderr, "WRONG: %s\n", error.what());
		return 1;
	}
	return 0;
}
