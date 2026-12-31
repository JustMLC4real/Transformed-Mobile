#include "mods_page.h"
#include "words.h"

namespace menu
{
	namespace
	{
		constexpr float kLeastWide = 262, kSpace = 18;
		constexpr float kNames = 106; // of a card, under the picture
		constexpr float kShape = 9 / 16.f;
		constexpr float kAbove = 6, kBeside = 8; // what the list has round the cards, for the glowing edge
		constexpr float kEdge = 10;              // how far that comes out of a card
	} // namespace

	void ModsPage::Draw(Canvas& canvas, Items& items)
	{
		mods::Mods& all = *m_kit.host.mods;
		all.Look();
		m_parts.DrawHeading(canvas, m_layout.left, Say("MODS"), Say("Made by players, from GameBanana"));
		const float right = m_layout.right;
		const std::string search = m_parts.bold.Known(all.Search());
		AddButton(canvas, items, {right - 560, 46, right - 292, 98}, search.empty() ? Say("SEARCH") : "\"" + search + "\"",
			Say("Looks for a mod or its maker"), m_kit.host.searchMods, !search.empty());
		AddButton(canvas, items, {right - 280, 46, right, 98}, Say(all.showsOwn ? "ALL MODS" : "MY MODS"),
			Say(all.showsOwn ? "Everything on GameBanana for this game" : "The mods that are on this device"),
			[this, &all]
			{
				all.showsOwn = !all.showsOwn;
				m_start = 0;
				m_kit.host.show(Page::kMods);
			},
			all.showsOwn);
		if (all.Shown().empty())
		{
			DrawNothing(canvas, items);
		}
	}

	void ModsPage::DrawNothing(Canvas& canvas, Items& items) const
	{
		mods::Mods& all = *m_kit.host.mods;
		const bool isWrong = !all.problem.empty() && !all.showsOwn;
		const std::string why = !all.Search().empty() && !all.IsLooking() && !isWrong ? Say("There is no mod with that name.")
								: all.showsOwn ? Say("There are no mods on this device yet.")
								: isWrong	   ? all.problem
											   : Say("Getting the mods...");
		const float middle = m_layout.screen.MiddleX();
		m_parts.din.DrawWrapped(canvas, why, middle, 340, 760, 18, 28, Align::kRound, isWrong ? kGold : kWhite);
		if (isWrong)
		{
			AddButton(canvas, items, {middle - 150, 400, middle + 150, 456}, Say("AGAIN"), Say("Tries it once more"),
				[&all] { all.TryAgain(); }, true);
		}
	}

	// ---- the cards

	Box ModsPage::ListArea() const
	{
		return {m_layout.left - kBeside, kPageTop - kAbove, m_layout.right + kBeside, kPageBottom};
	}

	Box ModsPage::ListBar() const
	{
		return {m_layout.right - 28, kPageTop, m_layout.right + 4, kPageBottom + 6};
	}

	ModsPage::Grid ModsPage::CardGrid() const
	{
		const float room = m_layout.right - m_layout.left - kScrollBar;
		const int columns = int((room + kSpace) / (kLeastWide + kSpace));
		const float wide = (room + kSpace) / float(columns) - kSpace;
		return {columns, wide, kWindowBand + (wide - 2 * kWindowBand) * kShape + kNames};
	}

	Box ModsPage::CardArea(const Grid& grid, int number) const
	{
		const float left = kBeside + float(number % grid.columns) * (grid.width + kSpace);
		const float top = kAbove + float(number / grid.columns) * (grid.height + kSpace);
		return {left, top, left + grid.width, top + grid.height};
	}

	float ModsPage::ListHeight() const
	{
		const Grid grid = CardGrid();
		const int count = int(m_kit.host.mods->Shown().size()), rows = (count + grid.columns - 1) / grid.columns;
		return rows ? float(rows) * (grid.height + kSpace) + 8 : 0;
	}

	void ModsPage::DrawList(Canvas& canvas, Items& items)
	{
		const Grid grid = CardGrid();
		int number = 0;
		Box edged = {};
		for (const mods::ModPointer& mod : m_kit.host.mods->Shown())
		{
			const Box area = CardArea(grid, number);
			if (canvas.Shows({area.left - kEdge, area.top - kEdge, area.right + kEdge, area.bottom + kEdge}))
			{
				DrawCard(canvas, *mod, area);
				edged = items.IsNextAimed() ? area : edged;
			}
			items.Add(area, Say("Shows what this mod does"),
				[this, mod, number]
				{
					m_opened = number;
					m_kit.host.showMod(mod);
				});
			++number;
		}
		if (edged.Width() > 0) // (last, as it goes over what is next to it)
		{
			m_parts.DrawEdge(canvas, edged);
		}
	}

	void ModsPage::DrawCard(Canvas& canvas, const mods::Mod& mod, const Box& area) const
	{
		constexpr float kNameHeight = 15, kAboutHeight = 12.5f, kAboutLine = 18;
		mods::Mods& all = *m_kit.host.mods;
		const Letters &bold = m_parts.bold, &din = m_parts.din;
		m_parts.DrawWindow(canvas, area);
		m_parts.DrawFilling(canvas, mod.smallPictures.empty() ? nullptr : all.FindPicture(mod.smallPictures[0]),
			{area.left + kWindowBand, area.top + kWindowBand, area.right - kWindowBand, area.bottom - kNames});
		const float left = area.left + 20, room = area.Width() - 40;
		for (const std::string& line : bold.FirstLines(bold.Known(mod.name), room, kNameHeight, 1))
		{
			bold.DrawFitted(canvas, line, left, area.bottom - 79, kNameHeight, room, Align::kFrom, kWhite);
		}
		float y = area.bottom - 57;
		for (const std::string& line : din.FirstLines(din.Known(mod.inShort), room, kAboutHeight, 2))
		{
			din.Draw(canvas, line, left, y, kAboutHeight, Align::kFrom, kWhite);
			y += kAboutLine;
		}
		din.DrawFitted(canvas, din.Known(mod.maker), left, area.bottom - 18, 12.5f, room, Align::kFrom, kSoft);
		if (all.library.Has(mod))
		{
			const bool isOn = all.library.IsOn(mod);
			m_parts.DrawPlate(canvas, Say(isOn ? "On" : "Off"), area.right - 44, area.top + 34, 14, isOn ? kGreen : kWhite);
		}
	}

	std::string ModsPage::LookOf(const Box& part) const
	{
		mods::Mods& all = *m_kit.host.mods;
		const Grid grid = CardGrid();
		std::string look;
		int number = 0;
		for (const mods::ModPointer& mod : all.Shown())
		{
			const Box area = CardArea(grid, number++);
			if (area.bottom + kEdge > part.top && area.top - kEdge < part.bottom)
			{
				const bool hasPicture = !mod->smallPictures.empty() && all.FindPicture(mod->smallPictures[0]);
				look += std::to_string(mod->id) + (hasPicture ? "p" : "") +
						(all.library.IsOn(*mod) ? "+" : all.library.Has(*mod) ? "-" : "") + " ";
			}
		}
		return look;
	}
} // namespace menu
