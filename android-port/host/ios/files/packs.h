// The packs that both versions of the game keep their files in: a list (.toc) and one or more parts (.M00, .M01, ...). What reads
// such a list is host/art/packs.h.
#pragma once
#include "art/packs.h"
#include "files/supplied_file.h"

namespace files
{
	std::string ListOf(const std::string& pack); // the name of its list
	std::string PartOf(const std::string& pack, size_t number);

	art::Bytes ReadPackList(const FilesByName& files, const std::string& pack); // ready to be looked in
	art::Bytes ReadPackList(const std::string& path);

	// The first part of a pack that is not there or is too short, by what its list says; or nothing. A part that was copied before
	// may be missing, as its original may have been deleted then; folder is where such copies are, or nothing.
	std::string LackingOf(const FilesByName& files, const std::string& pack, const std::string& folder);
} // namespace files
