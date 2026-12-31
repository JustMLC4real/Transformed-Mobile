// Which files the port needs of the PC version, and how to find them in what the player chose. The Android app has the same in
// PcVersion.java.
#pragma once
#include "files/supplied_file.h"

namespace files
{
	extern const char* const kFrontend; // its packs, without what their files end with
	extern const char* const kPcPacks[3];
	extern const char* const kBanks;
	extern const char* const kStreams;

	// Its files by the names they get here (such as Data/Frontend.toc); nothing when it isn't among these.
	FilesByName FindPcVersion(const FileList& files);

	// What is wrong with the files that were found, for the player to read; or nothing. What is in the folder already may be missing.
	std::string ProblemOfPcVersion(const FilesByName& files, const std::string& folder);

	// The first of the needed files that is not in the folder, or nothing.
	std::string MissingIn(const std::string& folder);

	// The first file in the folder that is shorter than the lists say, or nothing: somebody is still putting it there. (It needs the
	// key out of the program: HasPackKey.)
	std::string CutOffIn(const std::string& folder);

	// Whether the list of a pack is of the version that the app needs, and not of an older or changed one.
	bool IsRightList(const std::string& pack, const std::string& path);

	std::string IsCutOff(const std::string& name); // that this one is
	std::string IsOther(const std::string& name);
} // namespace files
