#include "copying_page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		// What is being copied: a file, and after three spaces how far it is.
		std::pair<std::string, std::string> PartsOf(const std::string& copying)
		{
			const std::string kBetween = "   ";
			const size_t end = copying.find(kBetween);
			return end == std::string::npos ? std::pair(copying, std::string())
											: std::pair(copying.substr(0, end), copying.substr(end + kBetween.size()));
		}
	} // namespace

	void CopyingPage::Draw(Canvas& canvas, Items& items)
	{
		if (m_parts.isPlain)
		{
			DrawPlain(canvas);
			return;
		}
		items.Add(SlotMachineArea(), Say("Three the same and you win. It is only for fun."), [this] { m_slotMachine.Spin(); }).isSilent =
			true;
		DrawProgress(canvas);
	}

	// The first piece of the copying, for which the game's own pictures are not there yet.
	void CopyingPage::DrawPlain(Canvas& canvas) const
	{
		const Status& status = m_kit.host.status;
		const float middle = m_layout.screen.MiddleX(), left = middle - 300, right = middle + 300;
		const auto [what, progress] = PartsOf(status.copying);
		m_parts.DrawWindow(canvas, {left, 200, right, 520}, Say("COPYING"));
		m_parts.din.DrawFitted(canvas, what, middle, 312, 20, 540, Align::kRound, kWhite);
		m_parts.din.DrawFitted(canvas, progress, middle, 344, 17, 540, Align::kRound, kSoft);
		canvas.FillRound({left + 40, 376, right - 40, 404}, 6, 0xB3050D33);
		canvas.FillRound({left + 43, 379, left + 43 + 514 * status.copied, 401}, 4, kCyan);
		m_parts.din.DrawWrapped(canvas, Say("Copying. Keep the app open."), middle, 448, 540, 17, 26, Align::kRound, kSoft);
	}

	float CopyingPage::PanelWidth() const
	{
		return std::clamp((m_layout.right - m_layout.left) * .37f, 300.f, 520.f);
	}

	float CopyingPage::SlotMachineScale() const
	{
		const float room = m_layout.right - m_layout.left - PanelWidth() - 40;
		return std::min(room / SlotMachine::kWide, 556 / SlotMachine::kHigh);
	}

	Box CopyingPage::SlotMachineArea() const
	{
		const float scale = SlotMachineScale(), wide = SlotMachine::kWide * scale, high = SlotMachine::kHigh * scale;
		const float space = m_layout.right - m_layout.left - PanelWidth() - wide;
		const float left = m_layout.left + space / 3, top = 336 - high / 2;
		return {left, top, left + wide, top + high};
	}

	Box CopyingPage::Panel() const
	{
		const float space = m_layout.right - m_layout.left - PanelWidth() - SlotMachine::kWide * SlotMachineScale();
		const float left = m_layout.right - PanelWidth() - space / 3;
		return {left, 96, left + PanelWidth(), 576};
	}

	Box CopyingPage::IconArea() const
	{
		constexpr float kY = 250, kHalf = 138 * 1.35f / 2;
		const float x = Panel().MiddleX();
		return {x - kHalf, kY - kHalf, x + kHalf, kY + kHalf};
	}

	void CopyingPage::DrawProgress(Canvas& canvas) const
	{
		const Status& status = m_kit.host.status;
		const Box panel = Panel();
		const float middle = panel.MiddleX(), room = panel.Width() - 50;
		const auto [what, progress] = PartsOf(status.copying);
		m_parts.DrawWindow(canvas, panel, Say("COPYING"));
		m_parts.din.DrawFitted(canvas, what, middle, 372, 18, room, Align::kRound, kWhite);
		m_parts.din.DrawFitted(canvas, progress, middle, 400, 16, room, Align::kRound, kSoft);
		// as the game's own sliders
		const float knobLeft = panel.left + 66, knobRight = panel.right - 66;
		const float knob = knobLeft + (knobRight - knobLeft) * status.copied;
		m_parts.DrawSlider(
			canvas, panel.left + 30, panel.right - 30, 450, 1.3f, (knob - panel.left - 30) / (panel.Width() - 60));
		m_parts.DrawKnob(canvas, knob, 450, 1.3f);
		m_parts.bold.Draw(
			canvas, std::to_string(int(status.copied * 100)) + "%", knob, 458, 19, Align::kRound, kWhite);
		m_parts.din.DrawWrapped(
			canvas, Say("Copying. Keep the app open."), middle, 528, panel.Width() - 40, 16, 24, Align::kRound, kSoft);
	}
} // namespace menu
