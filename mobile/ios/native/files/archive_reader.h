// Reads what the player's files may be packed in besides a zip: .rar, .7z, .tar with or without .gz or .xz, and the rarer kinds of
// .zip. The work is done by the reading parts of libarchive and liblzma (host/libraries); it goes through a file from front to
// back, and to go back it begins anew, so the files are best taken in their order. The Android app has the same in Archive.java.
#pragma once
#include "files/supplied_file.h"

namespace files
{
	// Its files, each with this before its path.
	FileList ListArchive(std::shared_ptr<const OpenFile> file, const std::string& pathBefore);
} // namespace files
