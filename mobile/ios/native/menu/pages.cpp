#include "pages.h"
#include "question.h"
#include "words.h"

namespace menu
{
	Pages::Pages(
		const Parts& parts, Options& options, const Layout& layout, Host host, std::function<void(const char*)> makeSound)
		: m_kit{parts, options, layout, std::move(host)}, slotMachine(std::move(makeSound)),
		  copying(m_kit, slotMachine), home(m_kit), credits(m_kit), buttons(m_kit), pads(m_kit), mods(m_kit), mod(m_kit),
		  m_settings(m_kit), m_test(m_kit), m_files(m_kit),
		  m_page(parts.isPlain ? Page::kFiles : Page::kHome)
	{
		m_kit.host.show = [this](Page page)
		{
			Show(page);
		};
		m_kit.host.showOnline = [this] { ShowOnline(); };
		m_kit.host.ask = [this](const Question& question)
		{
			Ask(question);
		};
	}

	PageView& Pages::Shown()
	{
		switch (m_page)
		{
		case Page::kHome:
			return home;
		case Page::kSettings:
			return m_settings;
		case Page::kButtons:
			return buttons;
		case Page::kPads:
			return pads;
		case Page::kTest:
			return m_test;
		case Page::kMods:
			return mods;
		case Page::kMod:
			return mod;
		case Page::kFiles:
			return IsCopying() ? static_cast<PageView&>(copying) : m_files;
		case Page::kCredits:
			return credits;
		}
	}

	void Pages::Show(Page page)
	{
		const Page from = m_page;
		page = IsPlain() ? Page::kFiles : page;
		if (page == Page::kMods && from != Page::kMod)
		{
			mods.BeginAt(0);
		}
		m_page = page;
		m_keptHelp.clear();
		++m_listNumber;
		Shown().Open();
		if (page == Page::kSettings && (from == Page::kButtons || from == Page::kPads))
		{
			m_settings.ShowGeneral(GeneralPart::kControls); // (where these two were opened)
		}
	}

	void Pages::ShowMod(const mods::ModPointer& shown, float down)
	{
		mods.BeginAt(down);
		mod.Show(shown);
		Show(Page::kMod);
	}

	void Pages::ShowOnline()
	{
		Show(Page::kSettings);
		m_settings.ShowGeneral(GeneralPart::kOnline);
	}

	bool Pages::GoBack()
	{
		if (IsAsking())
		{
			questionItems.all.back().press();
			return true;
		}
		if (m_page == Page::kHome || IsPlain() || IsCopying())
		{
			return false;
		}
		if (!Shown().GoBack())
		{
			const bool isUnderSettings = m_page == Page::kButtons || m_page == Page::kPads || m_page == Page::kTest;
			Show(isUnderSettings ? Page::kSettings : m_page == Page::kMod ? Page::kMods : Page::kHome);
		}
		return true;
	}

	void Pages::Draw(Canvas& canvas)
	{
		items.all.clear();
		Shown().Draw(canvas, items);
		if (!HasWholeScreen())
		{
			DrawBottom(canvas);
		}
	}

	void Pages::DrawList(Canvas& canvas)
	{
		listItems.all.clear();
		m_settings.keptHelp = m_keptHelp;
		Shown().DrawList(canvas, listItems);
	}

	void Pages::Press(bool isInList, int number, int step)
	{
		const Item item = (isInList ? listItems : items).all[size_t(number)];
		const Page page = m_page;
		const int list = Shown().ListShown();
		m_keptHelp = item.help;
		if (step && item.step)
		{
			item.step(step);
		}
		else if (item.press)
		{
			item.press();
		}
		if (m_page != page)
		{
			m_keptHelp.clear();
		}
		else if (Shown().ListShown() != list)
		{
			++m_listNumber;
		}
	}

	// ---- questions

	void Pages::Ask(const Question& question)
	{
		m_question = question;
		++m_questionNumber;
	}

	bool Pages::Close(int number)
	{
		const bool isThere = IsAsking() && number == m_questionNumber;
		if (isThere)
		{
			m_question = {};
		}
		return isThere;
	}

	void Pages::DrawAsked(Canvas& canvas)
	{
		questionItems.all.clear();
		if (!IsAsking())
		{
			return;
		}
		DrawQuestion(canvas, m_kit.parts, m_kit.layout, m_question, questionItems,
			[this](int button)
			{
				const auto actions = m_question.actions; // (it may ask something else)
				m_question = {};
				if (button < int(actions.size()) && actions[size_t(button)])
				{
					actions[size_t(button)]();
				}
			});
	}

	// ---- the line at the bottom with what the chosen thing does, and the round button back

	void Pages::DrawBottom(Canvas& canvas)
	{
		constexpr float kLineY = 646, kHelpY = 676;
		const Layout& layout = m_kit.layout;
		const Parts& parts = m_kit.parts;
		float left = layout.left + 6;
		std::string help = m_keptHelp;
		const int aimed = items.pressed >= 0 ? items.pressed : items.aimed;
		if (aimed >= 0 && aimed < int(items.all.size()))
		{
			help = items.all[size_t(aimed)].help;
		}
		else if (listItems.aimed >= 0 && listItems.aimed < int(listItems.all.size()))
		{
			help = listItems.all[size_t(listItems.aimed)].help;
		}
		else if (help.empty() && Shown().BeginsInList() && !listItems.all.empty())
		{
			help = listItems.all[0].help;
		}
		else if (help.empty() && !items.all.empty())
		{
			help = items.all[size_t(Shown().MainItem())].help;
		}
		if (m_page != Page::kHome && !IsPlain() && !IsCopying())
		{
			parts.DrawBackButton(canvas, layout.left + 26, 673, 35, items.IsNextDown() || items.IsNextAimed());
			items.Add({layout.left - 14, 634, layout.left + 66, 714}, Say("Back"), [this] { GoBack(); });
			left = layout.left + 84;
		}
		if (m_page != Page::kCredits)
		{
			canvas.DrawLine(left, layout.right, kLineY, 1.4f, 0x99A9C3EE);
			parts.din.DrawFitted(canvas, help, left, kHelpY, 17, layout.right - left, Align::kFrom, kWhite);
		}
	}
} // namespace menu
