#include "files_page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	void FilesPage::Draw(Canvas& canvas, Items& items)
	{
		const Host& host = m_kit.host;
		m_parts.DrawHeading(canvas, m_layout.left, Say("FILES"), Say("From your own copies of the game"));
		const float middle = m_layout.screen.MiddleX(), half = std::min(middle - m_layout.left, 560.f);
		DrawVersion(canvas, items, middle - half, middle - 11,
			{Say("PC VERSION"),
				Say("The folder of Sonic & All-Stars Racing Transformed from your PC, about 8 GB. You can also drag it "
					"onto this app "
					"in Finder or iTunes."),
				Say("CHOOSE FOLDER"), Say("Choose a folder on the device"), !host.files.game.empty(), true,
				host.chooseFolder});
		DrawVersion(canvas, items, middle + 11, middle + half,
			{Say("IOS VERSION"),
				Say("Gives you the iOS touch buttons and pause menu, but the game works without. Choose the .ipa of "
					"version 2.0."),
				Say("CHOOSE FILE"), Say("Choose a file on the device"), host.files.hasIos, false, host.chooseFile});
		m_parts.din.DrawWrapped(canvas, Message(), middle, 540, half * 2 - 20, 17, 26, Align::kRound, kWhite);
		if (!host.files.game.empty() && host.files.busy.empty())
		{
			AddButton(canvas, items, {middle - 230, 578, middle + 230, 628}, Say("HOME SCREEN ICON"),
				Say("Puts a shortcut on your home screen, with the icon of your own version of the game"), host.makeShortcut);
		}
		const float right = m_layout.right;
		AddButton(canvas, items, {right - 532, 46, right - 272, 98}, Say("EXPORT SAVE"),
			Say("Puts your progress in a file, for another device or the PC version"), host.exportSave);
		AddButton(canvas, items, {right - 260, 46, right, 98}, Say("LOAD SAVE"),
			Say("Takes your progress from such a file, also from the PC version"), host.importSave);
	}

	// What there is to do, or what went wrong.
	std::string FilesPage::Message() const
	{
		const Files& files = m_kit.host.files;
		return !files.busy.empty()      ? files.busy
			   : !files.problem.empty() ? files.problem
			   : files.game.empty()     ? Say("Choose your PC version. The iOS version can also come later.")
										: Say("The game is ready. There is nothing to do.");
	}

	// One of the two versions, with whether it is there and the button to choose it.
	void FilesPage::DrawVersion(Canvas& canvas, Items& items, float left, float right, const Version& version) const
	{
		constexpr float kBottom = 456;
		m_parts.DrawWindow(canvas, {left, kPageTop, right, kBottom}, version.name);
		m_parts.din.DrawWrapped(canvas, version.about, left + 26, 204, right - left - 52, 17, 28, Align::kFrom, kWhite);
		if (version.isThere)
		{
			canvas.DrawTick(left + 38, 348, 13);
		}
		m_parts.din.Draw(canvas,
			Say(version.isThere    ? "On the device"
				: version.isNeeded ? "Still needed"
								   : "Not needed"),
			left + (version.isThere ? 62 : 26), 354, 18, Align::kFrom,
			version.isThere    ? kGreen
			: version.isNeeded ? kGold
							   : kWhite);
		AddButton(canvas, items, {left + 20, 380, right - 20, 436}, version.button, version.help, version.choose,
			version.isNeeded && !version.isThere);
	}
} // namespace menu
