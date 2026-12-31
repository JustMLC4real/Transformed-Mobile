// A file in what the player chose (supply.h): in a folder, or packed in something.
#pragma once
#include "files/stream.h"
#include <map>
#include <optional>
#include <vector>

namespace files
{
	// What the player chose, or a file in the chosen folder: when the player's own copy is to go, this goes.
	struct Document
	{
		std::string path;

		void Delete() const; // (what can't be deleted stays: nothing is lost then)
		bool IsOnDiskOf(const std::string& folder) const;
	};

	class SuppliedFile
	{
	public:
		SuppliedFile(std::string path, int64_t size, int order = -1) : path(std::move(path)), size(size), order(order) {}

		virtual ~SuppliedFile() = default;

		const std::string path; // its folders and name, within what was chosen; what is packed is as in a folder of that name
		const int64_t size;
		const int order; // its number in an archive that is read from front to back; below 0 when it can be read at any time
		Document document;
		bool isPacked = false;

		bool IsInOrder() const { return order >= 0; }

		virtual std::unique_ptr<Stream> Open() const = 0;

		// Where it lies as it is, or nothing when it is packed.
		virtual std::optional<Zone> Where() const { return std::nullopt; }

		std::string ReadAll(int64_t most) const; // fails when it is larger

	private:
		mutable std::string m_kept; // (going back in an archive takes long)
	};

	using FileList = std::vector<std::shared_ptr<SuppliedFile>>;
	using FilesByName = std::map<std::string, std::shared_ptr<SuppliedFile>>; // by the names that they get here
} // namespace files
