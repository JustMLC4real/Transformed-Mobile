#include "launcher/player_icon.h"
#include "files/ios_version.h"
#include "guest.h"
#include "launcher/save_file.h"
#include "player_program.h"
#include <cstring>
#include <optional>

namespace
{
	// The largest icon in a Windows program. ProgramIcon.java does the same for the Android app.
	class ProgramIcon
	{
	public:
		explicit ProgramIcon(const std::string& program) : m_in(program) {}

		// As an .ico file with only that one; nothing: there is none.
		std::string Read()
		{
			constexpr size_t kHeadPlace = 0x3C, kRest = 24, kResources = 96 + 2 * 8;
			const size_t head = U32(kHeadPlace);
			m_sectionCount = U16(head + 6);
			m_sections = head + kRest + U16(head + 20);
			const std::optional<size_t> resources = PlaceOf(U32(head + kRest + kResources));
			if (m_in.compare(0, 2, "MZ") || !resources)
			{
				return "";
			}
			m_resources = *resources;
			Look(0, 0);
			return m_largest.empty() ? "" : WithHead(m_largest);
		}

	private:
		uint32_t U32(size_t at) const
		{
			uint32_t value = 0;
			if (at + sizeof(value) <= m_in.size())
			{
				memcpy(&value, m_in.data() + at, sizeof(value));
			}
			return value;
		}

		uint32_t U16(size_t at) const { return U32(at) & 0xFFFF; }

		// Where in the file something is that has this place in memory.
		std::optional<size_t> PlaceOf(uint32_t address) const
		{
			constexpr size_t kSectionSize = 40;
			for (size_t i = 0; i < m_sectionCount; ++i)
			{
				const size_t section = m_sections + kSectionSize * i;
				const uint32_t start = U32(section + 12);
				if (address >= start && address - start < U32(section + 16))
				{
					return address - start + U32(section + 20);
				}
			}
			return {};
		}

		// The lists are three deep: the kind, the number, the language.
		void Look(size_t list, int depth)
		{
			constexpr uint32_t kIcon = 3, kIsList = 0x80000000;
			const size_t head = m_resources + list;
			const uint32_t count = U16(head + 12) + U16(head + 14);
			for (uint32_t i = 0; i < count; ++i)
			{
				const size_t entry = head + 16 + 8 * i;
				const uint32_t to = U32(entry + 4);
				if (depth == 0 && U32(entry) != kIcon)
				{
					continue;
				}
				if ((to & kIsList) && depth < 3)
				{
					Look(to & ~kIsList, depth + 1);
				}
				else
				{
					Take(m_resources + to);
				}
			}
		}

		void Take(size_t description)
		{
			const std::optional<size_t> at = PlaceOf(U32(description));
			const size_t size = U32(description + 4);
			if (at && size > m_largest.size() && *at + size <= m_in.size())
			{
				m_largest = m_in.substr(*at, size);
			}
		}

		// The size is left 0, which is 256: whoever reads it takes the picture's own.
		static std::string WithHead(const std::string& icon)
		{
			const uint16_t head[] = {0, 1, 1, 0, 0, 1, 32};
			const uint32_t rest[] = {uint32_t(icon.size()), sizeof(head) + sizeof(uint32_t) * 2};
			std::string file(reinterpret_cast<const char*>(head), sizeof(head));
			file.append(reinterpret_cast<const char*>(rest), sizeof(rest));
			return file + icon;
		}

		const std::string& m_in;
		size_t m_sections = 0, m_sectionCount = 0, m_resources = 0;
		std::string m_largest;
	};

	UIImage* ImageOf(const std::string& data)
	{
		return data.empty() ? nil : [UIImage imageWithData:[NSData dataWithBytes:data.data() length:data.size()]];
	}
} // namespace

PlayerIcon FindPlayerIcon(const std::string& appFolder, const std::string& game)
{
	if (UIImage* const icon = ImageOf(ReadFile(files::IosIcon(appFolder))))
	{
		return {icon, true};
	}
	const std::string program = game.empty() ? "" : ReadFile(game + "/" + kPlayerProgram);
	return {program.empty() ? nil : ImageOf(ProgramIcon(program).Read()), false};
}
