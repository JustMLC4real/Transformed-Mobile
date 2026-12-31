#include "home_page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		constexpr int kTabs = 5;
		constexpr float kTabTop = 520, kTabHeight = 66;
	} // namespace

	float HomePage::LogoHeight() const
	{
		return std::min(390.f, (m_layout.right - m_layout.left) / 2);
	}

	void HomePage::Draw(Canvas& canvas, Items& items)
	{
		const Host& host = m_kit.host;
		const int level = m_options.Level();
		AddTab(canvas, items, 0, Say("PLAY"), "flag",
			Say("Start the game at this level") + ": " + Options::NameOf(level) + ", " +
				m_options.LabelOf(level, kResolution) + ", " +
				Say("up to %s frames a second", {m_options.LabelOf(level, kFrameRate)}),
			host.play);
		AddTab(canvas, items, 1, Say("SETTINGS"), "gear", Say("Picture quality, language and device test"),
			[&host] { host.show(Page::kSettings); });
		AddTab(canvas, items, 2, Say("MODS"), "ribbon", Say("Other characters and tracks, made by players"),
			[&host] { host.show(Page::kMods); });
		AddTab(canvas, items, 3, Say("FILES"), "card", Say("Your own copies of the game"),
			[&host] { host.show(Page::kFiles); });
		AddTab(canvas, items, 4, Say("UPDATES"), "globe", Say("Looks whether there is a new version of this app"),
			host.lookForUpdate);
		AddButton(canvas, items, {m_layout.right - 220, 46, m_layout.right, 98}, Say("CREDITS"),
			Say("Who made this app and the game"), [&host] { host.show(Page::kCredits); });
		AddButton(canvas, items, {m_layout.left, 46, m_layout.left + 220, 98}, Say("SAVE LOG"),
			Say("Puts what happened at the last start in a file, for when something goes wrong"), host.saveLog);
		m_parts.din.Draw(canvas, Say("Version %s", {host.version}), m_layout.right, 700, 13, Align::kUpTo, kSoft);
	}

	void HomePage::AddTab(Canvas& canvas, Items& items, int number, const std::string& text, const std::string& picture,
		const std::string& help, std::function<void()> press) const
	{
		const float step = (m_layout.right - m_layout.left) / kTabs;
		const float left = m_layout.left + step * float(number), right = left + step - 6;
		const bool isLit =
			!items.usesPad ? number == 0 || items.IsNextDown() : items.IsNextAimed(); // (the first is the main one)
		const bool isNew = number == kTabs - 1 && m_kit.host.status.hasUpdate; // (the last one is that of the updates)
		m_parts.DrawTab(canvas, {left, kTabTop, right, kTabTop + kTabHeight}, text, picture, isLit, isNew);
		items.Add({left, kTabTop - 14, right, kTabTop + 78}, help, std::move(press));
	}
} // namespace menu
