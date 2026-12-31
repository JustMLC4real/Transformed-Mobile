// The files in what the player chose, whatever way they come: in a folder, or packed in a zip (an .ipa is one too), .rar, .7z or
// .tar, also when that lies in the folder or in another one. The Android app has the same in Supply.java.
#pragma once
#include "files/supplied_file.h"

namespace files
{
	FileList FilesInFolder(const std::string& folder);
	FileList FilesInPacked(const std::string& path);
	// Those in the zips and .ipa files among them, which are opened too. Fails when one can't be opened and nothing came of the
	// others.
	FileList FilesInInner(const FileList& files);
} // namespace files
