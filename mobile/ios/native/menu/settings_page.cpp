#include "settings_page.h"
#include "device_test.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		constexpr float kLevelWidth = 342, kLevelHeight = 80, kLevelStep = 84.4f;
		// The buttons above the list: those that put a level back, or the parts of the general settings.
		constexpr float kResetTop = 180, kResetBottom = 230, kPanelButtonText = 14.5f;
		constexpr float kListSide = 18; // between the edge of the panel and what is in it
	} // namespace

	void SettingsPage::Open()
	{
		m_showsGeneral = false;
	}

	// ---- on the left

	void SettingsPage::Draw(Canvas& canvas, Items& items)
	{
		m_parts.DrawHeading(canvas, m_layout.left, Say("SETTINGS"), Say("Choose a level and change it"));
		for (int level = 0; level < kLevels; ++level)
		{
			DrawLevel(canvas, items, level);
		}
		DrawGeneral(canvas, items);
		// (last, as it goes over what is next to it)
		const int edged = items.usesPad ? items.aimed : MainItem();
		if (edged >= 0 && edged <= kLevels)
		{
			const float top = kPageTop + float(edged) * kLevelStep;
			m_parts.DrawEdge(canvas, {m_layout.left, top, m_layout.left + kLevelWidth, top + kLevelHeight});
		}
		DrawPanel(canvas, items);
		AddButton(canvas, items, {m_layout.right - 250, 46, m_layout.right, 98}, Say("DEVICE TEST"),
			Say("Let your device drive a short race to find the best level"), [this] { m_kit.host.show(Page::kTest); });
	}

	// The button of a level or, after those, of the general settings. The level in use stays lit when those are shown.
	void SettingsPage::DrawChoice(Canvas& canvas, Items& items, int number, const std::string& help)
	{
		const float top = kPageTop + float(number) * kLevelStep;
		const Box area = {m_layout.left, top, m_layout.left + kLevelWidth, top + kLevelHeight};
		m_parts.DrawButton(canvas, area, number == MainItem() || number == m_options.Level() || items.IsNextDown());
		items.Add(area, help,
			[this, number]
			{
				m_showsGeneral = number == kLevels;
				if (number < kLevels)
				{
					m_options.ChooseLevel(number);
				}
			});
		items.all.back().isChoice = true;
	}

	void SettingsPage::DrawLevel(Canvas& canvas, Items& items, int level)
	{
		const std::optional<DeviceTest> test = DeviceTest::Read(m_options.TestResult());
		DrawChoice(canvas, items, level, Options::About(level));
		const float left = m_layout.left, top = kPageTop + float(level) * kLevelStep;
		m_parts.DrawMedal(canvas, level, left + 58, top + kLevelHeight / 2, 68);
		if (level == m_options.Level())
		{
			canvas.DrawTick(left + 84, top + kLevelHeight - 19, 12);
		}
		const std::string name = Options::NameOf(level);
		const float room = kLevelWidth - 186, nameY = top + (test ? 38 : 45); // (below the gloss)
		m_parts.bold.DrawFitted(canvas, name, left + 116, nameY, 19, room, Align::kFrom, kWhite);
		float x = left + 134 + std::min(room, m_parts.bold.Width(name, 19));
		if (m_options.IsChanged(level))
		{
			m_parts.DrawPicture(canvas, "star", x, nameY - 7, 21);
			x += 27;
		}
		if (test && test->BestLevel(m_options) == level)
		{
			m_parts.DrawPicture(canvas, "ribbon", x + 2, nameY - 7, 26);
		}
		const auto line = [&](const std::string& text, float y, float high)
		{
			m_parts.din.DrawFitted(canvas, text, left + 117, y, high, kLevelWidth - 130, Align::kFrom, kSoft);
		};
		line(m_options.LabelOf(level, kResolution), nameY + (test ? 17 : 21), test ? 13 : 14);
		if (test)
		{
			const auto rate = [&](bool isHot)
			{
				return std::to_string(test->RateOf(m_options, level, isHot));
			};
			line(test->CanHave(level) ? Say("cool %s · hot %s", {rate(false), rate(true)}) : Say("TOO HEAVY?"),
				nameY + 32, 13);
		}
	}

	void SettingsPage::DrawGeneral(Canvas& canvas, Items& items)
	{
		DrawChoice(canvas, items, kLevels, Say("Language, controls, renderer and playing together"));
		const float left = m_layout.left, top = kPageTop + kLevels * kLevelStep, room = kLevelWidth - 130;
		m_parts.DrawGear(canvas, left + 58, top + kLevelHeight / 2, 29, m_showsGeneral);
		m_parts.bold.DrawFitted(canvas, Say("GENERAL"), left + 116, top + 38, 19, room, Align::kFrom, kWhite);
		const auto line = [&](const std::string& name, const std::string& value, float y)
		{
			m_parts.din.DrawFitted(canvas, Say(name) + ": " + value, left + 117, y, 13, room, Align::kFrom, kSoft);
		};
		line("Language", m_options.LanguageLabel(false), top + 55);
		line("Touch controls", m_options.ControlsLabel(), top + 70);
	}

	// ---- on the right

	float SettingsPage::PanelLeft() const
	{
		return m_layout.left + kLevelWidth + 22;
	}

	void SettingsPage::DrawPanel(Canvas& canvas, Items& items)
	{
		const int level = m_options.Level();
		std::string title = m_showsGeneral ? Say("GENERAL") : Options::NameOf(level);
		if (!m_showsGeneral && m_options.IsChanged(level))
		{
			const std::optional<DeviceTest> test = DeviceTest::Read(m_options.TestResult());
			const bool isOptimized = test && m_options.IsOptimized(*test, level);
			title = Say(isOptimized ? "%s  OPTIMIZED" : "%s  CHANGED", {title});
		}
		m_parts.DrawWindow(canvas, {PanelLeft(), kPageTop, m_layout.right, kPageBottom}, title);
		m_showsGeneral ? DrawParts(canvas, items) : DrawResets(canvas, items);
	}

	// The parts of the general settings, in the order of GeneralPart.
	void SettingsPage::DrawParts(Canvas& canvas, Items& items)
	{
		struct Part
		{
			std::string name, help;
		};
		const Part parts[] = {
			{Say("GAME"), Say("Languages, quick start and what is unlocked")},
			{Say("CONTROLS"), Say("Touch buttons, controllers and vibration")},
			{Say("GRAPHICS"), Say("What draws the game, and how AGES looks")},
			{Say("ONLINE"), Say("Race together with others")},
		};
		constexpr int kParts = int(std::size(parts));
		constexpr float kSpace = 8, kBesideName = 24;
		const float left = PanelLeft() + kListSide, step = (m_layout.right - kListSide - left + kSpace) / kParts;
		const float room = step - kSpace - kBesideName;
		float textHeight = kPanelButtonText; // as high as fits the longest
		for (const Part& part : parts)
		{
			textHeight = std::min(textHeight, kPanelButtonText * room / m_parts.bold.Width(part.name, kPanelButtonText));
		}
		for (int i = 0; i < kParts; ++i)
		{
			const float partLeft = left + float(i) * step;
			AddButton(canvas, items, {partLeft, kResetTop, partLeft + step - kSpace, kResetBottom}, parts[i].name, parts[i].help,
				[this, i] { m_part = GeneralPart(i); }, int(m_part) == i, textHeight);
			items.all.back().isInPanel = items.all.back().isChoice = true;
		}
	}

	// Back to the level as it comes, or as it suits this device; lit when that is how it stands.
	void SettingsPage::DrawResets(Canvas& canvas, Items& items)
	{
		const int level = m_options.Level();
		const std::optional<DeviceTest> test = DeviceTest::Read(m_options.TestResult());
		const float left = PanelLeft() + kListSide, right = m_layout.right - kListSide, width = (right - left - 12) / 2;
		AddReset(canvas, items, left, left + width, Say("RESET TO DEFAULT"),
			Say("Puts everything in this level back to how it came"), !m_options.IsChanged(level),
			[this, level] { m_options.Restore(level); });
		AddReset(canvas, items, right - width, right, Say("RESET TO OPTIMIZED"),
			Say(test ? "Resets this level, with a resolution that stays smooth on your device, even when it is hot"
					 : "This needs the device test first"),
			test && m_options.IsOptimized(*test, level),
			[this, level, test]
			{
				if (test)
				{
					m_options.Optimize(*test, level);
				}
				else
				{
					m_kit.host.offerTest();
				}
			});
	}

	void SettingsPage::AddReset(Canvas& canvas, Items& items, float left, float right, const std::string& text,
		const std::string& help, bool isSo, std::function<void()> press) const
	{
		AddButton(canvas, items, {left, kResetTop, right, kResetBottom}, text, help, std::move(press), isSo, kPanelButtonText);
		items.all.back().isInPanel = true;
	}

	Box SettingsPage::ListArea() const
	{
		return {PanelLeft() + 4, 236, m_layout.right - 4, 620};
	}

	float SettingsPage::ListHeight() const
	{
		return float(Rows().size()) * kRowStep + kListEnd;
	}

	void SettingsPage::DrawList(Canvas& canvas, Items& items)
	{
		const Box list = ListArea();
		const bool canScroll = ListHeight() > list.Height();
		float top = 4;
		for (const Row& row : Rows())
		{
			DrawRow(canvas, items, row, {14, top, list.Width() - (canScroll ? kScrollBar - 4 : 14), top + kRowHeight});
			top += kRowStep;
		}
	}

	std::vector<SettingsPage::Row> SettingsPage::Rows() const
	{
		if (m_showsGeneral)
		{
			switch (m_part)
			{
			case GeneralPart::kGame:
				return GameRows();
			case GeneralPart::kControls:
				return ControlsRows();
			case GeneralPart::kGraphics:
				return GraphicsRows();
			case GeneralPart::kOnline:
				return OnlineRows();
			}
		}
		std::vector<Row> rows;
		const int level = m_options.Level();
		const std::vector<Setting> settings = m_options.Settings();
		for (int i = 0; i < int(settings.size()); ++i)
		{
			const Setting& setting = settings[size_t(i)];
			const int index = m_options.IndexOf(level, i);
			rows.push_back({setting.name, setting.help, setting.labels[size_t(index)], index > 0,
				index + 1 < int(setting.values.size()), m_options.IsChanged(level, i),
				[this, i](int way) { m_options.Step(i, way); }, {}});
		}
		return rows;
	}

	SettingsPage::Row SettingsPage::LanguageRow(
		bool isOfGame, const std::string& name, const std::string& help, const std::string& helpWithout) const
	{
		const std::string about = isOfGame && !m_kit.host.files.hasSpeech(m_options.GameLanguage())
									  ? Say("The speech in this language is not on the device yet and stays English. You can get it at "
											"Files.")
									  : Say(m_options.HasDeviceLanguage(isOfGame) ? help : helpWithout);
		return {Say(name), about,
			m_options.LanguageLabel(isOfGame), m_options.CanStepLanguage(isOfGame, -1),
			m_options.CanStepLanguage(isOfGame, 1), false,
			[this, isOfGame](int way) { m_options.StepLanguage(isOfGame, way); }, {}};
	}

	SettingsPage::Row SettingsPage::SwitchRow(
		const std::string& name, const std::string& help, bool isOn, void (Options::*set)(bool)) const
	{
		return {Say(name), Say(help), Say(isOn ? "On" : "Off"), isOn, !isOn, false,
			[this, set](int way) { (m_options.*set)(way > 0); }, {}};
	}

	std::vector<SettingsPage::Row> SettingsPage::GameRows() const
	{
		return {
			LanguageRow(false, "Launcher language", "The language of this start screen. Device follows your device.",
				"The language of this start screen. It does not have your device's language, so Automatic is English."),
			LanguageRow(true, "Game language", "Texts and speech in the game. Device follows your device.",
				"Texts and speech in the game. It does not have your device's language, so Automatic is English."),
			SwitchRow("Quick start", "Skips the logos and the movie: the game goes straight to the title screen.",
				m_options.HasQuickStart(), &Options::SetQuickStart),
			SwitchRow("Unlock everything",
				"All characters, tracks and modes are open. Your own progress is kept apart and comes back when you "
				"turn this off.",
				m_options.HasAllUnlocked(), &Options::SetAllUnlocked),
			{Say("Credits"), Say("Who made this app and the game"), Say("Show"), false, false, false, {},
				[this] { m_kit.host.show(Page::kCredits); }},
		};
	}

	std::vector<SettingsPage::Row> SettingsPage::ControlsRows() const
	{
		const bool canShake = m_options.CanShake();
		return {
			{Say("Touch controls"),
				Say(m_options.HasTouchScreens() ? "The buttons, race screen and pause menu of the mobile game or of "
												  "the Windows version, or steering by "
												  "tilting your device. A controller always gets the Windows ones."
												: "These are the buttons of the Windows version. For the iOS ones, "
												  "choose an iOS version at Files."),
				m_options.ControlsLabel(), m_options.CanStepControls(-1), m_options.CanStepControls(1), false,
				[this](int way) { m_options.StepControls(way); }, {}},
			{Say("Touch buttons"),
				Say("Drag the buttons to where you want them, and make them larger or smaller. For the touch controls "
					"chosen "
					"above."),
				Say("Edit"), false, false, m_options.Places().IsChanged(), {},
				[this] { m_kit.host.show(Page::kButtons); }},
			{Say("Touch vibration"),
				Say(canShake
						? "Your device vibrates when you are hit, land or get a boost. Controllers have their own, at "
						  "Controller buttons."
						: "This device has nothing to vibrate with."),
				canShake ? m_options.TouchShakeLabel() : Say("Not possible"), m_options.CanStepTouchShake(-1),
				m_options.CanStepTouchShake(1), false,
				[this](int way)
				{
					if (m_options.StepTouchShake(way))
					{
						m_kit.host.tryDeviceShake(m_options.TouchShake());
					}
				},
				{}},
			{Say("Controller buttons"), Say("Choose which button of your controller does what in a race."), Say("Edit"),
				false, false, false, {}, [this] { m_kit.host.show(Page::kPads); }},
		};
	}

	std::vector<SettingsPage::Row> SettingsPage::GraphicsRows() const
	{
		const bool usesJustVk = m_options.UsesJustVk();
		return {
			{Say("Renderer"),
				Say("What turns the game's drawing into work for the graphics chip. JustMTL was made for this game on Apple's chips. If "
					"something looks wrong, try JustVK."),
				usesJustVk ? "JustVK" : "JustMTL", usesJustVk, !usesJustVk, false,
				[this](int way) { m_options.SetUsesJustVk(way > 0); }, {}},
			{Say("Show numbers"),
				Say("At the top of the screen: the frames a second, the memory that the game takes, and how warm the "
					"battery is."),
				m_options.ReadoutLabel(), m_options.CanStepReadout(-1), m_options.CanStepReadout(1), false,
				[this](int way) { m_options.StepReadout(way); }, {}},
			{Say("Dreamcast logo"),
				Say("On AGES. Blue as on PAL consoles, orange as on NTSC. Automatic follows your country."),
				m_options.LogoColourLabel(), m_options.CanStepLogoColour(-1), m_options.CanStepLogoColour(1), false,
				[this](int way) { m_options.StepLogoColour(way); }, {}},
			SwitchRow("Hornet shake",
				"AGES's car rocks as the Hornet in the arcade game Daytona USA, quicker the faster it goes.",
				m_options.HasHornetShake(), &Options::SetHornetShake),
		};
	}

	std::vector<SettingsPage::Row> SettingsPage::OnlineRows() const
	{
		const Online& online = m_options.online;
		return {
			{Say("Play together"),
				Say(online.HasServer()
						? "Race against others, with Matchmaking and Custom Game in the game's menu. Wi-Fi is for devices in the "
						  "same network, Internet for everywhere. Everyone needs the same mods."
						: "Race against others in the same Wi-Fi network, with Matchmaking and Custom Game in the game's menu. "
						  "Everyone needs the same mods."),
				online.Label(), online.CanStep(-1), online.CanStep(1), false,
				[this](int way)
				{
					m_options.online.Step(way);
					m_kit.host.choseWay();
				},
				{}},
			{Say("Your name"), Say("What others see when you play together."), online.Name(), false, false, false, {},
				m_kit.host.chooseName},
			{Say("Friend's code"),
				Say("Goes straight to a friend's game. Your friend sees the code in the lobby, under the title."), Say("Enter"),
				false, false, false, {}, m_kit.host.joinFriend},
		};
	}

	// Only the arrows change something; a touch elsewhere explains the setting.
	void SettingsPage::DrawRow(Canvas& canvas, Items& items, const Row& row, const Box& area) const
	{
		const float middle = area.left + area.Width() * .46f,
					y = area.MiddleY(); // the name is before it, the value after it
		const bool isLit = items.usesPad ? items.IsNextAimed() : row.help == keptHelp;
		m_parts.DrawButton(canvas, area, isLit);
		if (isLit)
		{
			m_parts.DrawEdge(canvas, area);
		}
		m_parts.bold.DrawFitted(
			canvas, Capitals(row.name), area.left + 20, y + 5.5f, 15.5f, middle - area.left - 56, Align::kFrom, kWhite);
		if (row.isChanged)
		{
			m_parts.DrawPicture(canvas, "star", middle - 20, y, 20);
		}
		if (!row.open)
		{
			m_parts.DrawArrow(canvas, middle + 30, y, -1, row.canGoLower);
			m_parts.DrawArrow(canvas, area.right - 34, y, 1, row.canGoHigher);
		}
		m_parts.DrawValue(canvas, {middle + 54, area.top + 6, area.right - 58, area.bottom - 6}, row.label);
		Item& item = items.Add(area, row.help, row.open);
		item.step = row.step;
		item.lowerUntil = middle + 58;
		item.higherFrom = area.right - 62;
		item.isInPanel = true;
	}
} // namespace menu
