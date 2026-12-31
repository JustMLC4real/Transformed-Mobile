#include "files/zip_reader.h"
#include "art/art.h"
#include <algorithm>
#include <cstring>
#include <exception>
#include <fcntl.h>
#include <thread>
#include <unistd.h>
#include <zlib.h>

namespace files
{
	namespace
	{
		constexpr uint16_t kAnyKind = 0x4B50; // "PK"
		constexpr uint32_t kFileHead = 0x04034B50, kListEntry = 0x02014B50, kListEnd = 0x06054B50;
		constexpr uint32_t kLargeListEnd = 0x06064B50, kLargeListEndPlace = 0x07064B50;
		constexpr int64_t kFileHeadSize = 30, kListEntrySize = 46, kListEndSize = 22;
		constexpr int64_t kLargeListEndSize = 56, kLargeListEndPlaceSize = 20;
		constexpr int64_t kLongestNote = 65535; // that the end may have after it
		constexpr int64_t kLargestList = 64 << 20;

		constexpr uint16_t kIsEncrypted = 1; // a flag
		// The extra data with the sizes that don't fit in 32 bits, and what stands in their usual place.
		constexpr uint16_t kLargeSizes = 1;
		constexpr int64_t kTooLarge = 0xFFFFFFFF;

		enum Method
		{
			kNotPacked = 0,
			kDeflate = 8,
			kDeflate64 = 9
		};

		template <class T>
		T ReadAt(const std::string& from, int64_t place)
		{
			T value;
			if (place < 0 || place + int64_t(sizeof value) > int64_t(from.size()))
			{
				FailDamaged();
			}
			memcpy(&value, &from[size_t(place)], sizeof value);
			return value;
		}

		int64_t ShortAt(const std::string& from, int64_t place)
		{
			return ReadAt<uint16_t>(from, place);
		}

		int64_t IntAt(const std::string& from, int64_t place)
		{
			return ReadAt<uint32_t>(from, place);
		}

		// Unpacks Deflate as it stands in a zip, without a head of its own.
		class InflateStream : public Stream
		{
		public:
			explicit InflateStream(std::unique_ptr<Stream> packed) : m_packed(std::move(packed)), m_block(1 << 18)
			{
				if (inflateInit2(&m_state, -MAX_WBITS) != Z_OK)
				{
					FailDamaged();
				}
			}

			~InflateStream() override { inflateEnd(&m_state); }

			size_t Read(void* to, size_t size) override
			{
				m_state.next_out = static_cast<Bytef*>(to);
				m_state.avail_out = uInt(size);
				while (!m_isAtEnd && m_state.avail_out == size)
				{
					if (!m_state.avail_in)
					{
						m_state.avail_in = uInt(m_packed->Read(m_block.data(), m_block.size()));
						m_state.next_in = m_block.data();
					}
					const int result = inflate(&m_state, Z_NO_FLUSH);
					m_isAtEnd = result == Z_STREAM_END;
					if (!m_isAtEnd && result != Z_OK)
					{
						FailDamaged();
					}
				}
				return size - m_state.avail_out;
			}

		private:
			const std::unique_ptr<Stream> m_packed;
			std::vector<uint8_t> m_block;
			z_stream m_state = {};
			bool m_isAtEnd = false;
		};

		// Deflate64 is unpacked into a pipe, on a thread of its own.
		class PipeStream : public Stream
		{
		public:
			explicit PipeStream(const Zone& packed)
			{
				int ends[2];
				if (pipe(ends))
				{
					FailDamaged();
				}
				m_end = ends[0];
				fcntl(ends[1], F_SETNOSIGPIPE, 1); // (else the reader can't go away before the end)
				m_thread = std::thread(
					[packed, to = ends[1]]
					{
						try
						{
							art::UnpackDeflate64(packed.file->number, packed.start, packed.size, to);
						}
						catch (const std::exception&) // the reader of the other end notices it
						{
						}
						close(to);
					});
			}

			~PipeStream() override
			{
				close(m_end); // (that ends the thread, when it isn't at its end)
				m_thread.join();
			}

			size_t Read(void* to, size_t size) override
			{
				const ssize_t came = read(m_end, to, size);
				if (came < 0)
				{
					FailDamaged();
				}
				return size_t(came);
			}

		private:
			int m_end;
			std::thread m_thread;
		};

		// Tells at its end when what comes out of a zip is not what went in.
		class CheckedStream : public Stream
		{
		public:
			CheckedStream(std::unique_ptr<Stream> in, int64_t size, uint32_t sum)
				: m_in(std::move(in)), m_left(size), m_wantedSum(sum)
			{
			}

			size_t Read(void* to, size_t size) override
			{
				const size_t came = m_in->Read(to, size);
				m_sum = crc32(m_sum, static_cast<const Bytef*>(to), uInt(came));
				m_left -= int64_t(came);
				if (m_left < 0 || (!came && size && (m_left || uint32_t(m_sum) != m_wantedSum)))
				{
					FailDamaged();
				}
				return came;
			}

		private:
			const std::unique_ptr<Stream> m_in;
			int64_t m_left;
			const uint32_t m_wantedSum;
			uLong m_sum = 0;
		};

		class ZippedFile : public SuppliedFile
		{
		public:
			struct Place
			{
				int64_t packedSize, head;
				int64_t method;
				uint32_t sum;
			};

			ZippedFile(const Zone& zip, const std::string& path, int64_t size, const Place& place)
				: SuppliedFile(path, size), m_zip(zip), m_place(place)
			{
			}

			bool IsKnownMethod() const
			{
				return m_place.method == kNotPacked || m_place.method == kDeflate || m_place.method == kDeflate64;
			}

			std::optional<Zone> Where() const override
			{
				return m_place.method == kNotPacked ? std::optional(Data()) : std::nullopt;
			}

			std::unique_ptr<Stream> Open() const override
			{
				std::unique_ptr<Stream> unpacked = m_place.method == kDeflate64 ? std::make_unique<PipeStream>(Data()) : Data().Open();
				if (m_place.method == kDeflate)
				{
					unpacked = std::make_unique<InflateStream>(std::move(unpacked));
				}
				return std::make_unique<CheckedStream>(std::move(unpacked), size, m_place.sum);
			}

		private:
			// After its own head, whose length may differ from what the list says.
			Zone Data() const
			{
				const std::string head = m_zip.Read(m_place.head, kFileHeadSize);
				if (IntAt(head, 0) != kFileHead)
				{
					FailDamaged();
				}
				return m_zip.Part(m_place.head + kFileHeadSize + ShortAt(head, 26) + ShortAt(head, 28), m_place.packedSize);
			}

			const Zone m_zip;
			const Place m_place;
		};

		// The list of the files stands before the end, which says where it is.
		std::string ReadList(const Zone& zip)
		{
			const int64_t tailSize = std::min(zip.size, kLongestNote + kListEndSize);
			const std::string tail = zip.Read(zip.size - tailSize, size_t(tailSize));
			int64_t end = tailSize - kListEndSize;
			while (end >= 0 && IntAt(tail, end) != kListEnd)
			{
				--end;
			}
			if (end < 0)
			{
				FailDamaged();
			}
			int64_t size = IntAt(tail, end + 12), place = IntAt(tail, end + 16);
			const int64_t largeEndPlace = end - kLargeListEndPlaceSize;
			if (largeEndPlace >= 0 && IntAt(tail, largeEndPlace) == kLargeListEndPlace)
			{
				const std::string largeEnd = zip.Read(ReadAt<int64_t>(tail, largeEndPlace + 8), kLargeListEndSize);
				if (IntAt(largeEnd, 0) != kLargeListEnd)
				{
					FailDamaged();
				}
				size = ReadAt<int64_t>(largeEnd, 40);
				place = ReadAt<int64_t>(largeEnd, 48);
			}
			if (size < 0 || size > kLargestList)
			{
				FailDamaged();
			}
			return zip.Read(place, size_t(size));
		}

		std::shared_ptr<ZippedFile> ReadEntry(const Zone& zip, const std::string& list, int64_t place, const std::string& pathBefore)
		{
			ZippedFile::Place where = {IntAt(list, place + 20), IntAt(list, place + 42), ShortAt(list, place + 10),
				ReadAt<uint32_t>(list, place + 16)};
			int64_t size = IntAt(list, place + 24);
			const int64_t nameStart = place + kListEntrySize, nameSize = ShortAt(list, place + 28);
			std::string name = list.substr(size_t(nameStart), size_t(nameSize));
			std::replace(name.begin(), name.end(), '\\', '/');

			int64_t extra = nameStart + nameSize;
			const int64_t extraEnd = extra + ShortAt(list, place + 30);
			while (extra + 4 <= extraEnd)
			{
				const int64_t kind = ShortAt(list, extra), length = ShortAt(list, extra + 2);
				int64_t value = extra + 4;
				const int64_t valueEnd = std::min(extraEnd, value + length);
				if (kind == kLargeSizes)
				{
					for (int64_t* const each : {&size, &where.packedSize, &where.head}) // only those that are needed, in this order
					{
						if (*each == kTooLarge && value + 8 <= valueEnd)
						{
							*each = ReadAt<int64_t>(list, value);
							value += 8;
						}
					}
				}
				extra += 4 + length;
			}
			return std::make_shared<ZippedFile>(zip, pathBefore + name, size, where);
		}
	} // namespace

	bool IsZip(const Zone& zone)
	{
		if (zone.size < kListEndSize)
		{
			Fail("this kind of file cannot be opened");
		}
		return ShortAt(zone.Read(0, 4), 0) == kAnyKind;
	}

	std::optional<FileList> ListZip(const Zone& zip, const std::string& pathBefore)
	{
		const std::string list = ReadList(zip);
		const int64_t size = int64_t(list.size());
		FileList files;
		for (int64_t place = 0; place + kListEntrySize <= size && IntAt(list, place) == kListEntry;)
		{
			const int64_t next =
				place + kListEntrySize + ShortAt(list, place + 28) + ShortAt(list, place + 30) + ShortAt(list, place + 32);
			if (next > size)
			{
				FailDamaged();
			}
			const std::shared_ptr<ZippedFile> file = ReadEntry(zip, list, place, pathBefore);
			if (file->path.empty() || file->path.back() != '/')
			{
				if (ShortAt(list, place + 8) & kIsEncrypted)
				{
					Fail("the file has a password");
				}
				if (!file->IsKnownMethod())
				{
					return std::nullopt;
				}
				files.push_back(file);
			}
			place = next;
		}
		return files;
	}
} // namespace files
