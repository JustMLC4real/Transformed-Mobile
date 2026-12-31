// Reads a zip, wherever it lies: in a file, or as it is in another zip. Also the large ones (Zip64), and Deflate64, which is what
// Windows itself makes of large files.
#pragma once
#include "files/supplied_file.h"

namespace files
{
	bool IsZip(const Zone& zone);
	// The files in it, each with this before its path. Nothing when one of them is packed in a way that isn't known here
	// (archive_reader.h may know it).
	std::optional<FileList> ListZip(const Zone& zip, const std::string& pathBefore);
} // namespace files
