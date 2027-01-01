#include "mod_page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		constexpr float kLineHeight = 25, kTextHeight = 16;
		constexpr float kShape = 9 / 16.f;
		constexpr float kListTop = 214, kFirstLine = 28;
	} // namespace

	void ModPage::Show(const mods::ModPointer& mod)
	{
		m_mod = mod;
		m_number = 0;
		m_isLarge = false;
		m_kit.host.mods->TryAgain();
	}

	bool ModPage::GoBack()
	{
		const bool was = m_isLarge;
		m_isLarge = false;
		return was;
	}

	float ModPage::PanelWidth() const
	{
		return std::min(560.f, (m_layout.right - m_layout.left) * .46f);
	}

	void ModPage::Draw(Canvas& canvas, Items& items)
	{
		if (m_isLarge)
		{
			DrawLargePicture(canvas, items);
			return;
		}
		const mods::Details* const page = m_kit.host.mods->FindDetails(m_mod);
		const Box toSite = {m_layout.right - 250, 46, m_layout.right, 98};
		m_parts.DrawHeading(canvas, m_layout.left, m_parts.bold.Known(m_mod->name),
			Say("Made by %s", {m_parts.din.Known(m_mod->maker)}), toSite.left - m_layout.left - 30);
		const Box panel = {m_layout.left, kPageTop, m_layout.left + PanelWidth(), kPageBottom};
		m_parts.DrawWindow(canvas, panel);
		Box picture = {panel.left + kWindowBand, panel.top + kWindowBand, panel.right - kWindowBand, 0};
		picture.bottom = picture.top + picture.Width() * kShape;
		DrawMainButton(canvas, items, page, picture.left + 14, picture.right - 14, picture.bottom);
		DrawPicture(canvas, items, picture);
		const float left = panel.right + 22;
		m_parts.DrawWindow(canvas, {left, kPageTop, m_layout.right, kPageBottom}, Say("ABOUT THIS MOD"));
		m_parts.din.Draw(canvas,
			Say("%s times viewed · %s likes", {std::to_string(m_mod->views), std::to_string(m_mod->likes)}), left + 26, 200, 15,
			Align::kFrom, kSoft);
		AddButton(canvas, items, toSite, "GAMEBANANA",
			Say("Opens the page of this mod in your browser"), [this] { m_kit.host.openPage(m_mod->Page()); });
	}

	// ---- on the left

	void ModPage::DrawPicture(Canvas& canvas, Items& items, const Box& area)
	{
		const std::vector<std::string>& pictures = m_mod->pictures;
		m_parts.DrawFilling(canvas, pictures.empty() ? nullptr : m_kit.host.mods->FindPicture(pictures[m_number]), area);
		if (pictures.empty())
		{
			return;
		}
		const bool isAimed = items.IsNextAimed();
		if (isAimed)
		{
			m_parts.DrawEdge(canvas, area);
		}
		const std::string help =
			items.usesPad && pictures.size() > 1
				? Say("Left and right: another picture. %s: the whole screen", {m_kit.host.pad().NameOfPress()})
				: Say("Shows the picture on the whole screen");
		m_pictureItem = int(items.all.size());
		items.Add(area, help, [this] { m_isLarge = true; }).step = [this](int way) { ShowNext(way); };
		DrawArrows(canvas, items, area.left, area.right, area.bottom, isAimed);
	}

	void ModPage::ShowNext(int way)
	{
		const size_t count = m_mod->pictures.size();
		m_number = (m_number + count + size_t(way)) % count;
	}

	void ModPage::DrawLargePicture(Canvas& canvas, Items& items)
	{
		const Box& screen = m_layout.screen;
		canvas.Fill(screen, 0xFF000000);
		if (const Picture* const picture = m_kit.host.mods->FindPicture(m_mod->pictures[m_number]))
		{
			const float scale = std::min(screen.Width() / picture->Width(), screen.Height() / picture->Height());
			const float halfWidth = picture->Width() * scale / 2, halfHeight = picture->Height() * scale / 2;
			canvas.Draw(*picture, picture->Whole(),
				{screen.MiddleX() - halfWidth, screen.MiddleY() - halfHeight, screen.MiddleX() + halfWidth,
					screen.MiddleY() + halfHeight});
		}
		items.Add(screen, "", [this] { GoBack(); }).step = [this](int way) { ShowNext(way); };
		DrawArrows(canvas, items, m_layout.left, m_layout.right, 696, items.usesPad);
	}

	void ModPage::DrawArrows(Canvas& canvas, Items& items, float left, float right, float bottom, bool isLit)
	{
		const size_t count = m_mod->pictures.size();
		if (count < 2)
		{
			return;
		}
		const float y = bottom - 30;
		DrawArrow(canvas, items, left + 8, y, -1, isLit);
		DrawArrow(canvas, items, right - 68, y, 1, isLit);
		m_parts.DrawPlate(canvas, std::to_string(m_number + 1) + " / " + std::to_string(count), (left + right) / 2, y + 12, 14, kWhite);
	}

	void ModPage::DrawArrow(Canvas& canvas, Items& items, float left, float y, int way, bool isLit)
	{
		m_parts.DrawBall(canvas, left + 30, y, 23, items.IsNextDown() || isLit);
		m_parts.DrawArrow(canvas, left + 30, y, way, true);
		items.Add({left, y - 26, left + 60, y + 26}, Say("Another picture"), [this, way] { ShowNext(way); }).isForFingers = true;
	}

	// What the player most likely wants with it is the page's first item: a controller begins there.
	void ModPage::DrawMainButton(
		Canvas& canvas, Items& items, const mods::Details* page, float left, float right, float pictureBottom)
	{
		mods::Mods& all = *m_kit.host.mods;
		const float top = pictureBottom + 18, bottom = top + 60, middle = (left + right) / 2;
		const Box whole = {left, top, right, bottom};
		const bool isFetching = all.Fetching() != nullptr;
		if (isFetching && all.Fetching()->id == m_mod->id)
		{
			AddButton(canvas, items, whole, Say("STOP") + "   " + std::to_string(int(all.Fetched() * 100)) + "%",
				Say("Stops the download"), [&all] { all.Stop(); });
			m_parts.DrawSlider(canvas, left + 10, right - 10, bottom + 34, 1.2f, all.Fetched());
		}
		else if (all.library.Has(*m_mod))
		{
			const bool isOn = all.library.IsOn(*m_mod);
			AddButton(canvas, items, {left, top, middle - 7, bottom}, Say(isOn ? "TURN OFF" : "TURN ON"),
				Say("From the next start of the game on"), [this, isOn] { Turn(!isOn); }, !isOn);
			AddButton(canvas, items, {middle + 7, top, right, bottom}, Say("DELETE"),
				Say("Removes this mod from the device. The game itself stays as it is."), [this] { AskToDelete(); });
			std::string state = Say(isOn ? "This mod is on." : "This mod is off.");
			if (all.library.HasSave(*m_mod))
			{
				state = Say(isOn ? "You play on with this progress. Your own comes back when you turn this off."
								 : "You play with your own progress.");
			}
			DrawState(canvas, state, left, right, bottom, isOn ? kGreen : kWhite);
		}
		else if (!all.problem.empty())
		{
			AddButton(canvas, items, whole, Say("AGAIN"), Say("Tries it once more"), [&all] { all.TryAgain(); }, true);
			DrawState(canvas, all.problem, left, right, bottom, kGold);
		}
		else if (!page)
		{
			DrawState(canvas, Say("Getting this mod..."), left, right, top, kWhite);
		}
		else if (page->choices.empty())
		{
			DrawState(canvas,
				Say("This mod only changes a part of the game that Windows needs. There is nothing for it to do here."), left, right, top,
				kGold);
		}
		else if (page->choices[0].racers)
		{
			AddButton(canvas, items, whole, Say("CHOOSE"), Say("Gets this mod and turns it on. The game's own files stay as they are."),
				[this, page] { Choose(*page); }, true);
			DrawState(canvas, Say(isFetching ? "Another mod is still being downloaded."
											 : "The app does this by itself, without a download."), left, right, bottom, kWhite);
		}
		else
		{
			const int64_t size = std::max<int64_t>(1, page->choices[0].size >> 20);
			AddButton(canvas, items, whole, Say("DOWNLOAD") + "   " + std::to_string(size) + " MB",
				Say("Gets this mod and turns it on. The game's own files stay as they are."), [this, page] { Choose(*page); }, true);
			DrawState(canvas,
				Say(isFetching				   ? "Another mod is still being downloaded."
					: page->isPartlyForWindows ? "A part of this mod is a program for Windows, and does nothing here."
											   : "Unpacking goes by itself."),
				left, right, bottom, kWhite);
		}
	}

	void ModPage::DrawState(
		Canvas& canvas, const std::string& state, float left, float right, float below, Colour colour) const
	{
		m_parts.din.DrawWrapped(
			canvas, state, (left + right) / 2, below + 34, right - left - 20, 16, 24, Align::kRound, colour);
	}

	// Some have more than one version, of which the game can have only one at a time.
	void ModPage::Choose(const mods::Details& page)
	{
		const auto all = m_kit.host.mods;
		if (page.choices.size() == 1 || all->Fetching())
		{
			all->Fetch(m_mod, page.choices[0]);
			return;
		}
		Question question = {Say("WHICH ONE?"), Say("This mod comes in more than one version."), {}, {}};
		if (page.choices[0].racers)
		{
			question = {Say("HOW MANY RACERS?"), Say("Yourself included. In the game itself there are 10."), {}, {}};
		}
		for (const mods::Choice& choice : page.choices)
		{
			question.buttons.push_back(m_parts.bold.Known(choice.name));
			question.actions.push_back([all, mod = m_mod, choice] { all->Fetch(mod, choice); });
		}
		question.buttons.push_back(Say("BACK"));
		m_kit.host.ask(question);
	}

	void ModPage::Turn(bool on)
	{
		m_kit.host.mods->library.Turn(*m_mod, on);
		m_kit.host.tellRival(*m_mod);
	}

	void ModPage::AskToDelete()
	{
		const bool hasSave = m_kit.host.mods->library.HasSave(*m_mod);
		m_kit.host.ask({Say("DELETE THIS MOD?"),
			Say(hasSave ? "What you reached with it goes too. Your own progress stays." : "You can download it again later."),
			{Say("DELETE"), Say("KEEP IT")},
			{[all = m_kit.host.mods, mod = m_mod] { all->library.Delete(*mod); }}});
	}

	// ---- on the right: what its maker says about it, as a list that scrolls

	Box ModPage::ListArea() const
	{
		return {m_layout.left + PanelWidth() + 26, kListTop, m_layout.right - 4, kPageBottom - 6};
	}

	Box ModPage::ListBar() const
	{
		const Box list = ListArea();
		return {m_layout.right - 38, list.top + 2, m_layout.right - 6, list.bottom};
	}

	std::string ModPage::About() const
	{
		const mods::Details* const page = m_kit.host.mods->FindDetails(m_mod);
		const std::string about = page ? m_parts.din.Known(page->about) : "";
		return page && about.empty() ? Say("Its maker wrote nothing about it.") : about;
	}

	float ModPage::ListHeight() const
	{
		const float room = ListArea().Width() - 82;
		return m_isLarge ? 0 : m_parts.din.HeightWrapped(About(), room, kTextHeight, kLineHeight) + 14;
	}

	void ModPage::DrawList(Canvas& canvas, Items&)
	{
		m_parts.din.DrawWrapped(
			canvas, About(), 22, kFirstLine, ListArea().Width() - 82, kTextHeight, kLineHeight, Align::kFrom, kWhite);
	}
} // namespace menu
