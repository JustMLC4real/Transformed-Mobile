#include "test_page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		constexpr float kFirstRow = 206, kStep = 76, kHeight = 74;
	} // namespace

	void TestPage::Draw(Canvas& canvas, Items& items)
	{
		m_parts.DrawHeading(canvas, m_layout.left, Say("DEVICE TEST"), Say("Which level suits your device?"));
		const std::optional<DeviceTest> test = DeviceTest::Read(m_options.TestResult());
		const float middle = m_layout.left + 440, left = middle + 22, right = m_layout.right;
		DrawExplanation(canvas, items, m_layout.left, middle, !test);
		m_parts.DrawWindow(canvas, {left, kPageTop, right, kPageBottom}, Say("RESULT"));
		if (test)
		{
			DrawResult(canvas, items, left, right, *test);
			return;
		}
		m_parts.din.DrawWrapped(canvas,
			Say("No result yet. After the test you see here how many frames a second to expect at each level."),
			(left + right) / 2, 340, right - left - 120, 19, 32, Align::kRound, kSoft);
	}

	void TestPage::DrawExplanation(Canvas& canvas, Items& items, float left, float right, bool isFirstTime) const
	{
		m_parts.DrawWindow(canvas, {left, kPageTop, right, kPageBottom}, Say("HOW IT WORKS"));
		m_parts.din.DrawWrapped(canvas,
			Say("The device drives part of a race by itself on one of the heaviest tracks. Now and then the picture "
				"stands still: "
				"it then tries every level.\n\nTakes about two minutes. Your progress in the game stays as it "
				"is.\n\nLet it cool "
				"down first when it is hot."),
			left + 28, 208, 390, 17, 28, Align::kFrom, kWhite);
		AddButton(canvas, items, {left + 24, 548, right - 24, 606}, Say(isFirstTime ? "START TEST" : "TEST AGAIN"),
			Say("Start the test"), m_kit.host.offerTest, isFirstTime);
	}

	void TestPage::DrawResult(Canvas& canvas, Items& items, float left, float right, const DeviceTest& test) const
	{
		// (on a screen that is not that wide, away from the buttons)
		const float hotX = std::min(left + (right - left) * .70f, right - 218);
		const float coolX = std::min(left + (right - left) * .52f, hotX - 96);
		m_parts.din.Draw(canvas, Say("cool"), coolX, 202, 16, Align::kRound, kSoft);
		m_parts.din.Draw(canvas, Say("hot"), hotX, 202, 16, Align::kRound, kSoft);
		const int best = test.BestLevel(m_options);
		for (int level = 0; level < kLevels; ++level)
		{
			const float top = kFirstRow + float(level) * kStep;
			DrawLevel(canvas, level, left, top, right, coolX, level == best, test.SteadyRate(level));
			if (test.CanHave(level))
			{
				for (const bool isHot : {false, true})
				{
					m_parts.bold.Draw(canvas, std::to_string(test.RateOf(m_options, level, isHot)),
						isHot ? hotX : coolX, top + 51, 24, Align::kRound, kWhite);
				}
			}
			else
			{
				m_parts.bold.DrawFitted(canvas, Say("TOO HEAVY?"), (coolX + hotX) / 2, top + 49, 19, hotX - coolX + 70,
					Align::kRound, kWhite);
			}
			DrawChoice(canvas, items, level, top, right);
		}
		const bool isBound = test.IsProcessorBound(m_options);
		m_parts.din.DrawFitted(canvas,
			Say(isBound ? "The processor sets the pace here: a lower level does not make it faster."
						: "Frames a second in the heaviest races, estimated from the test."),
			(left + right) / 2, 607, 14.5f, right - left - 40, Align::kRound, isBound ? kGold : kSoft);
	}

	void TestPage::DrawLevel(
		Canvas& canvas, int level, float left, float top, float right, float numbersX, bool isBest,
		int steadyRate) const
	{
		// (only told when it is more than the usual 60)
		const std::string more = steadyRate > 60 ? Say("STEADY UP TO %s", {std::to_string(steadyRate)}) : "";
		if (isBest)
		{
			m_parts.DrawThinEdge(canvas, {left + 18, top + 2, right - 18, top + kHeight - 2}, kGreen);
		}
		m_parts.DrawMedal(canvas, level, left + 58, top + 40, 66);
		m_parts.bold.DrawFitted(canvas, Options::NameOf(level), left + 104, top + (isBest || !more.empty() ? 37 : 49), 19,
			numbersX - left - 160, Align::kFrom, kWhite);
		if (isBest)
		{
			m_parts.DrawPicture(canvas, "ribbon", left + 115, top + 57, 24);
		}
		const std::string below = !isBest ? more : Say("BEST FIT") + (more.empty() ? "" : " · " + more);
		m_parts.bold.DrawFitted(canvas, below, left + (isBest ? 130 : 104), top + 62.5f, 11.5f, numbersX - left - 176,
			Align::kFrom, kWhite);
	}

	// The button to choose a level; the chosen one looks as what is chosen does in the game's menus.
	void TestPage::DrawChoice(Canvas& canvas, Items& items, int level, float top, float right) const
	{
		const bool isChosen = m_options.Level() == level;
		AddButton(
			canvas, items, {right - 176, top + 14, right - 28, top + 66}, Say(isChosen ? "CHOSEN" : "CHOOSE"),
			Options::About(level), [this, level] { m_options.ChooseLevel(level); }, isChosen, 15);
	}
} // namespace menu
