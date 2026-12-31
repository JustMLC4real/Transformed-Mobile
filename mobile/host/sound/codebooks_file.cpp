#include "codebooks_file.h"
#include "vorbis_codebook.h"
#include <cstdio>
#include <cstring>

namespace sound
{
	namespace
	{
		const unsigned kPointers = CodebookSet::kBooks + 1; // the last one is the end
		const uint32_t kBooksSize = 71991;                  // of all books together

		std::vector<uint8_t> ReadFile(const std::string& path)
		{
			std::vector<uint8_t> data;
			if (FILE* const file = fopen(path.c_str(), "rb"))
			{
				fseek(file, 0, SEEK_END);
				data.resize(ftell(file));
				rewind(file);
				data.resize(fread(data.data(), 1, data.size(), file));
				fclose(file);
			}
			return data;
		}

		// A Windows program, as it is on disk. It speaks in addresses that it has when it runs.
		class WindowsProgram
		{
		public:
			explicit WindowsProgram(const std::vector<uint8_t>& file) : m_file(file)
			{
				const uint32_t header = Number(0x3c);
				m_sections = Number(header + 6) & 0xffff;
				m_firstSection = header + 24 + (Number(header + 20) & 0xffff);
				m_base = Number(header + 52);
			}

			uint32_t Number(size_t place) const
			{
				uint32_t number = 0;
				if (place + 4 <= m_file.size())
				{
					memcpy(&number, &m_file[place], 4);
				}
				return number;
			}

			// Where in the file this address is; 0: nowhere.
			size_t PlaceOf(uint32_t address) const
			{
				const uint32_t offset = address - m_base;
				for (uint32_t i = 0; i < m_sections; ++i)
				{
					const uint32_t section = m_firstSection + i * 40;
					const uint32_t start = Number(section + 12), size = Number(section + 16);
					if (offset >= start && offset < start + size)
					{
						return offset - start + Number(section + 20);
					}
				}
				return 0;
			}

		private:
			const std::vector<uint8_t>& m_file;
			uint32_t m_sections, m_firstSection, m_base;
		};

		// The books are known by the list of pointers to them: each one further than the one before, and as far from
		// the first to the last as all books take.
		bool IsListOfBooks(const WindowsProgram& program, size_t place)
		{
			if (program.Number(place + CodebookSet::kBooks * 4) - program.Number(place) != kBooksSize)
			{
				return false;
			}
			for (unsigned i = 0; i < CodebookSet::kBooks; ++i)
			{
				if (program.Number(place + i * 4) >= program.Number(place + i * 4 + 4))
				{
					return false;
				}
			}
			return true;
		}

		std::vector<uint8_t> TakeOutOf(const std::vector<uint8_t>& file)
		{
			const WindowsProgram program(file);
			for (size_t list = 0; list + CodebookSet::kOffsetBytes <= file.size(); list += 4)
			{
				const size_t data = IsListOfBooks(program, list) ? program.PlaceOf(program.Number(list)) : 0;
				if (!data || data + kBooksSize > file.size())
				{
					continue;
				}
				std::vector<uint8_t> books(CodebookSet::kOffsetBytes + kBooksSize);
				for (unsigned i = 0; i < kPointers; ++i)
				{
					const uint32_t offset = program.Number(list + i * 4) - program.Number(list);
					memcpy(&books[i * 4], &offset, 4);
				}
				memcpy(&books[CodebookSet::kOffsetBytes], &file[data], kBooksSize);
				return books;
			}
			return {};
		}
	} // namespace

	std::vector<uint8_t> ReadCodebooks(std::initializer_list<std::string> paths)
	{
		const size_t kLeast = CodebookSet::kOffsetBytes + 1000;
		for (const std::string& path : paths)
		{
			const std::vector<uint8_t> file = ReadFile(path);
			const bool isProgram = file.size() >= 2 && file[0] == 'M' && file[1] == 'Z';
			std::vector<uint8_t> books = isProgram ? TakeOutOf(file) : file;
			if (books.size() >= kLeast)
			{
				return books;
			}
		}
		return {};
	}
} // namespace sound
