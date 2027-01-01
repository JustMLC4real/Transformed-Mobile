#include "home_page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		constexpr float kTabTop = 520, kTabHeight = 66;
		constexpr float kLargestName = 20;
		// The row may go so far beyond the line under it, on either side, where a name would have to be small otherwise.
		constexpr float kMostBeyond = 44;
		constexpr float kSpace = 6; // between two tabs
		constexpr float kButtonWidth = 220;
	} // namespace

	float HomePage::LogoHeight() const
	{
		return std::min(390.f, (m_layout.right - m_layout.left) / 2);
	}

	void HomePage::Draw(Canvas& canvas, Items& items)
	{
		const Host& host = m_kit.host;
		const int level = m_options.Level();
		const std::string names[kTabs] = {Say("PLAY"), Say("SETTINGS"), Say("MODS"), Say("FILES")};
		const Row row = RowOf(names);
		AddTab(canvas, items, row, 0, names[0], "flag",
			Say("Start the game at this level") + ": " + Options::NameOf(level) + ", " +
				m_options.LabelOf(level, kResolution) + ", " +
				Say("up to %s frames a second", {m_options.LabelOf(level, kFrameRate)}),
			host.play);
		AddTab(canvas, items, row, 1, names[1], "gear", Say("Picture quality, language and device test"),
			[&host] { host.show(Page::kSettings); });
		AddTab(canvas, items, row, 2, names[2], "ribbon", Say("Other characters and tracks, made by players"),
			[&host] { host.show(Page::kMods); });
		AddTab(canvas, items, row, 3, names[3], "card", Say("Your own copies of the game"),
			[&host] { host.show(Page::kFiles); });
		const std::string credits = Say("CREDITS"), updates = Say("UPDATES");
		const std::string saveLog = Say("SAVE LOG"), online = Say("ONLINE");
		const float textHeight = std::min(row.nameHeight, HeightOfButtonTexts({credits, updates, saveLog, online}));
		const float right = m_layout.right, left = m_layout.left;
		AddButton(canvas, items, {right - kButtonWidth, 46, right, 98}, credits, Say("Who made this app and the game"),
			[&host] { host.show(Page::kCredits); }, false, textHeight);
		AddButton(canvas, items, {right - kButtonWidth, 110, right, 162}, updates,
			Say("Looks whether there is a new version of this app"), host.lookForUpdate, false, textHeight);
		if (host.status.hasUpdate)
		{
			m_parts.DrawPicture(canvas, "star", right - kButtonWidth + 2, 114, 38);
		}
		AddButton(canvas, items, {left, 46, left + kButtonWidth, 98}, saveLog,
			Say("Puts what happened at the last start in a file, for when something goes wrong"), host.saveLog, false, textHeight);
		AddButton(canvas, items, {left, 110, left + kButtonWidth, 162}, online,
			Say("Race together with others") + ": " + m_options.online.Label(), host.showOnline, false, textHeight);
		m_parts.din.Draw(canvas, Say("Version %s", {host.version}), m_layout.right, 700, 13, Align::kUpTo, kSoft);
	}

	// All as wide, and their names as high as fits the longest.
	HomePage::Row HomePage::RowOf(const std::string (&names)[kTabs]) const
	{
		const float beside = Parts::BesideTabName(kTabHeight) + kSpace;
		float widest = 0;
		for (const std::string& name : names)
		{
			widest = std::max(widest, m_parts.bold.Width(name, kLargestName));
		}
		const float room = m_layout.right - m_layout.left;
		const float beyond = std::clamp((kTabs * (widest + beside) - room) / 2, 0.f, kMostBeyond);
		const float step = (room + 2 * beyond) / kTabs;
		return {m_layout.left - beyond, step, kLargestName * std::min(1.f, (step - beside) / widest)};
	}

	// As high as fits the longest.
	float HomePage::HeightOfButtonTexts(const std::vector<std::string>& texts) const
	{
		constexpr float kLargest = 17, kRoom = kButtonWidth - 28;
		float height = kLargest;
		for (const std::string& text : texts)
		{
			height = std::min(height, kLargest * kRoom / m_parts.bold.Width(text, kLargest));
		}
		return height;
	}

	void HomePage::AddTab(Canvas& canvas, Items& items, const Row& row, int number, const std::string& text,
		const std::string& picture, const std::string& help, std::function<void()> press) const
	{
		const float left = row.left + row.step * float(number), right = left + row.step - kSpace;
		const bool isLit =
			!items.usesPad ? number == 0 || items.IsNextDown() : items.IsNextAimed(); // (the first is the main one)
		m_parts.DrawTab(canvas, {left, kTabTop, right, kTabTop + kTabHeight}, text, row.nameHeight, picture, isLit);
		items.Add({left, kTabTop - 14, right, kTabTop + 78}, help, std::move(press));
	}
} // namespace menu
