// The iOS version in what the player chose: only its pack "common" is used, and the app's icon. The Android app has the same in
// IosVersion.java.
#pragma once
#include "files/supplied_file.h"

namespace files
{
	// Its files, by names such as common.toc; nothing when it isn't among these.
	FilesByName FindIosVersion(const FileList& files);

	// What is wrong with the files that were found, for the player to read; or nothing. (Without the PC version's program their
	// list can't be read yet: then the copying finds it.)
	std::string ProblemOfIosVersion(const FilesByName& files);

	// Keeps the few files that the app uses, together some 30 MB, and the icon. An older version may not have all of them:
	// LacksTouchScreens.
	void KeepIosVersion(const FilesByName& files, const std::string& appFolder);

	std::string IosFolder(const std::string& appFolder); // where they are kept
	std::string IosIcon(const std::string& appFolder);   // the file with the icon, when there is one
	bool HasIosVersion(const std::string& appFolder);
} // namespace files
