#include "files_page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		constexpr float kBottom = 456;
		constexpr float kChoiceTop = 468, kChoiceBottom = 514; // the row with what becomes of the player's copies
		constexpr float kChoiceWide = 210;                     // of it: what it is now
		constexpr float kSaveWide = 260, kSaveStep = 272;      // the buttons for the player's progress
	} // namespace

	void FilesPage::Draw(Canvas& canvas, Items& items)
	{
		const Host& host = m_kit.host;
		const Files& files = host.files;
		const bool isLooking = !host.status.looking.empty(), canCopy = files.canCopy && !isLooking;
		const bool isWrong = !host.status.problem.empty() && !isLooking;
		m_parts.DrawHeading(canvas, m_layout.left, Say("FILES"), Say("From your own copies of the game"),
			m_layout.right - 3 * kSaveStep - m_layout.left);
		const float middle = m_layout.screen.MiddleX(), half = std::min(middle - m_layout.left, 560.f);
		DrawVersion(canvas, items, middle - half, middle - 11,
			{Say("PC VERSION"),
				Say("The folder of Sonic & All-Stars Racing Transformed from your PC, or a .zip, .7z or .rar of it. About 8 GB."),
				files.isPcChosen, files.hasPc, true});
		DrawVersion(canvas, items, middle + 11, middle + half,
			{Say("IOS VERSION"),
				Say("Gives you the iOS touch buttons and pause menu, but the game works without. The .ipa, or a .zip, .7z or .rar "
					"with it."),
				files.isIosChosen, files.hasIos, false});
		if (canCopy)
		{
			DrawDeletesCopies(canvas, items, middle, half);
		}
		m_parts.din.DrawWrapped(canvas, Message(), middle, canCopy ? 540 : 556, half * 2 - 20, 17, 26, Align::kRound,
			isWrong ? kGold : kWhite);
		if (canCopy)
		{
			AddButton(canvas, items, {middle - 230, isWrong ? 576.f : 530.f, middle + 230, isWrong ? 628.f : 590.f},
				Say("START COPYING"), Say("Copies what the game needs and gets everything ready"), host.copyFiles, true);
		}
		else if (files.isReady && !isLooking && !isWrong)
		{
			AddButton(canvas, items, {middle - 230, 578, middle + 230, 628}, Say("HOME SCREEN ICON"),
				Say("Puts a shortcut on your home screen, with the icon of your own version of the game"), host.makeShortcut);
		}
		if (!isLooking)
		{
			DrawSaveButtons(canvas, items);
		}
	}

	void FilesPage::DrawSaveButtons(Canvas& canvas, Items& items) const
	{
		const Host& host = m_kit.host;
		const std::string names[] = {Say("EXPORT SAVE"), Say("LOAD SAVE"), Say("DELETE SAVE")};
		const float textHeight = HeightOfTexts({names[0], names[1], names[2]}, 17, kSaveWide - 26);
		const auto add = [&](int place, const std::string& help, const std::function<void()>& press)
		{
			const float left = m_layout.right - kSaveWide - float(2 - place) * kSaveStep;
			AddButton(canvas, items, {left, 46, left + kSaveWide, 98}, names[place], help, press, false, textHeight);
		};
		add(0, Say("Puts your progress in a file, for another device or the PC version"), host.exportSave);
		add(1, Say("Takes your progress from such a file, also from the PC version"), host.importSave);
		add(2, Say("Deletes your progress, to start the game from the beginning"), host.deleteSave);
	}

	void FilesPage::DrawDeletesCopies(Canvas& canvas, Items& items, float middle, float half) const
	{
		const Host& host = m_kit.host;
		const float wide = half - 11;
		AddChoice(canvas, items, {middle - wide / 2, kChoiceTop, middle + wide / 2, kChoiceBottom}, Say("YOUR OWN COPY"),
			host.files.deletesCopies ? Say("Goes after copying") : Say("Stays"), kChoiceWide,
			Say("Without it the game takes only half the space. You need it again if you ever remove this app."),
			[this]
			{
				if (m_kit.host.files.deletesCopies)
				{
					m_kit.host.setDeletesCopies(false);
					return;
				}
				AskToDelete();
			});
	}

	void FilesPage::AskToDelete() const
	{
		const Host& host = m_kit.host;
		host.ask({Say("DELETE YOUR COPY?"),
			Say("What you chose is deleted while it is copied. If you ever remove this app, you need a copy of the game again."),
			{Say("DELETE IT"), Say("KEEP IT")}, {[&host] { host.setDeletesCopies(true); }}});
	}

	// What there is to do, or what went wrong.
	std::string FilesPage::Message() const
	{
		const Files& files = m_kit.host.files;
		const Status& status = m_kit.host.status;
		if (!status.looking.empty() || !status.problem.empty())
		{
			return status.looking.empty() ? status.problem : status.looking;
		}
		if (files.canCopy)
		{
			return "";
		}
		if (!files.hasPc)
		{
			return Say("Choose your PC version. The iOS version can also come later.");
		}
		if (files.lacksTouch)
		{
			return Say("This iOS version does not have the buttons that the app knows, so you get the Windows ones. Choose iOS version "
					   "2.0 for the iOS buttons.");
		}
		return files.hasSpeech(m_options.GameLanguage())
				   ? Say("The game is ready. There is nothing to do.")
				   : Say("The game is ready. Only the speech (%s) is still missing: choose your PC version again. Only what is "
						 "missing is copied.",
						 {m_options.NameOfGameLanguage()});
	}

	// One of the two versions, with whether it is there and the buttons to choose it.
	void FilesPage::DrawVersion(Canvas& canvas, Items& items, float left, float right, const Version& version) const
	{
		const Host& host = m_kit.host;
		const bool isLooking = !host.status.looking.empty(), isGood = version.isChosen || version.isThere;
		m_parts.DrawWindow(canvas, {left, kPageTop, right, kBottom}, version.name);
		m_parts.din.DrawWrapped(canvas, version.about, left + 26, 204, right - left - 52, 17, 28, Align::kFrom, kWhite);
		if (isGood)
		{
			canvas.DrawTick(left + 38, 348, 13);
		}
		const std::string state = version.isChosen   ? Say("Found")
								  : version.isThere  ? Say("On the device")
								  : version.isNeeded ? Say("Still needed")
													 : Say("Optional");
		m_parts.din.Draw(canvas, state, left + (isGood ? 62 : 26), 354, 18, Align::kFrom,
			isGood ? kGreen : version.isNeeded ? kGold : kWhite);
		const float middle = (left + right) / 2;
		const bool isLit = version.isNeeded && !isGood && !isLooking;
		const auto unlessLooking = [isLooking](const std::function<void()>& choose)
		{
			return isLooking ? [] {} : choose;
		};
		AddButton(canvas, items, {left + 20, 380, middle - 7, 436}, Say("CHOOSE FILE"), Say("Choose a file on the device"),
			unlessLooking(host.chooseFile), isLit);
		AddButton(canvas, items, {middle + 7, 380, right - 20, 436}, Say("CHOOSE FOLDER"), Say("Choose a folder on the device"),
			unlessLooking(host.chooseFolder), isLit);
	}
} // namespace menu
