// A sound package on the storage, of which only the parts that are used are in memory. Together the packages are nearly a
// gigabyte: an iPhone with 3 GB has too few addresses for all of that beside the game itself.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace sound
{
	// A part of a file, there for as long as this is. The system reads it when it is looked at, and may let go of it again.
	class FilePart
	{
	public:
		// size: of the file from there. nullptr: it can't be had.
		static std::shared_ptr<const FilePart> Open(int file, size_t offset, size_t size);
		~FilePart();
		FilePart(const FilePart&) = delete;

		const uint8_t* Data() const { return m_data; }

	private:
		FilePart() = default;

		void* m_mapped = nullptr; // from the start of a page
		size_t m_mappedSize = 0;
		const uint8_t* m_data = nullptr;
	};

	// Has the first part of this, which is in a FilePart, read from the storage already.
	void ReadAhead(const uint8_t* data, size_t size);

	class PackageFile
	{
	public:
		explicit PackageFile(const std::string& path);
		~PackageFile();
		PackageFile(const PackageFile&) = delete;

		size_t Size() const { return m_size; } // 0: it isn't there

		// nullptr: that isn't in the file.
		std::shared_ptr<const FilePart> Part(size_t offset, size_t size) const;

	private:
		int m_file = -1;
		size_t m_size = 0;
	};
} // namespace sound
