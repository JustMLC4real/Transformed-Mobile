#include "credits_page.h"
#include "words.h"
#include <algorithm>
#include <sstream>

namespace menu
{
	namespace
	{
		constexpr float kFirstLine = 110; // where it stands when nothing has rolled
		constexpr float kLetterRoom = 6;  // under a line's letters
		constexpr float kLetterHeight = 18.5f, kSecondColumn = 323;
		constexpr float kLastLine = 360;
		constexpr Colour kHeading = 0xFF91F1FC;
	} // namespace

	CreditsPage::CreditsPage(Kit& kit) : PageView(kit)
	{
		m_lines = {">" + Say("iOS version"), "JustMLC", "", ">Re-Transformed", "Tyaap", "", "", ""};
		std::istringstream lines(kit.host.credits);
		for (std::string line; std::getline(lines, line);)
		{
			m_lines.push_back(line);
		}
	}

	void CreditsPage::Draw(Canvas& canvas, Items&)
	{
		const Box screen = m_layout.screen;
		canvas.FillGradient({0, screen.top, screen.right * .62f, screen.bottom}, {0xD9000010, 0x00000010}, true);
		const float high = std::min(300.f, (m_layout.right - m_layout.left) * .27f);
		m_parts.DrawPicture(canvas, "logo", m_layout.right - 40 - high, 340, high);
	}

	Box CreditsPage::Area() const
	{
		return {m_layout.left + 104, m_layout.screen.top, m_layout.left + 760, m_layout.screen.bottom};
	}

	float CreditsPage::End() const
	{
		return kFirstLine + float(Count() - 1) * kLineHeight - kLastLine;
	}

	float CreditsPage::TopAt(float position) const
	{
		return position + kLineHeight - kLetterRoom - kFirstLine + m_layout.screen.top;
	}

	void CreditsPage::DrawLines(Canvas& canvas, int first, int count) const
	{
		for (int i = 0; i < count && first + i < Count(); ++i)
		{
			const std::string& line = m_lines[size_t(first + i)];
			const float y = float(i + 1) * kLineHeight - kLetterRoom;
			if (line[0] == '>')
			{
				m_parts.din.Draw(canvas, line.substr(1), 0, y, kLetterHeight, Align::kFrom, kHeading);
				continue;
			}
			const size_t tab = line.find('\t');
			m_parts.din.Draw(canvas, line.substr(0, tab), 0, y, kLetterHeight, Align::kFrom, kWhite);
			if (tab != std::string::npos)
			{
				m_parts.din.Draw(canvas, line.substr(tab + 1), kSecondColumn, y, kLetterHeight, Align::kFrom, kWhite);
			}
		}
	}
} // namespace menu
