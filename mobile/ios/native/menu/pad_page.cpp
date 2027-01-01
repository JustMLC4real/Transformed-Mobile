#include "pad_page.h"
#include "words.h"
#include <algorithm>
#include <cmath>

namespace menu
{
	namespace
	{
		constexpr float kKnob = 38; // half of the slider's knob

		// The pictures of the controller, and where its buttons are on them, in the pictures' own points.
		constexpr float kFrontAt = 274, kTopAt = 436, kPictureScale = .72f;
		constexpr float kStickWay = 24; // from a stick's middle, and the D-pad's

		struct Spot
		{
			bool isOnTop;
			float x, y, radius;
		};

		Spot SpotOf(int button)
		{
			constexpr Spot kCross = {false, 136, 146, 37}, kLeftStick = {false, 78, 74, 30},
						   kRightStick = {false, 256, 146, 30};
			switch (button)
			{
			case 4: // START, SELECT, and the sticks when they are pressed
				return {false, 242, 78, 12};
			case 5:
				return {false, 155, 78, 12};
			case 6:
				return kLeftStick;
			case 7:
				return kRightStick;
			case PadChoice::kLeftBumper:
				return {true, 55, 77, 24};
			case PadChoice::kRightBumper:
				return {true, 303, 77, 24};
			case 12: // A, B, X and Y
				return {false, 316, 109, 15};
			case 13:
				return {false, 348, 77, 15};
			case 14:
				return {false, 285, 76, 15};
			case 15:
				return {false, 316, 45, 15};
			case PadChoice::kLeftTrigger:
				return {true, 68, 30, 24};
			case PadChoice::kRightTrigger:
				return {true, 295, 30, 24};
			default:
				return button < 4 ? kCross : button < PadChoice::kSticks + 4 ? kLeftStick : kRightStick;
			}
		}
	} // namespace

	void PadPage::Open()
	{
		FindPad(); // (without one there is no list)
		m_waiting = -1;
	}

	bool PadPage::GoBack()
	{
		const bool wasWaiting = m_waiting >= 0;
		m_waiting = -1;
		return wasWaiting;
	}

	void PadPage::FindPad()
	{
		const Pad now = m_kit.host.pad();
		if (!now.isThere)
		{
			m_choice.reset();
			m_waiting = -1;
		}
		else if (!m_choice || now.key != m_pad.key)
		{
			m_choice.emplace(m_options.Folder(), now.key, now.isSony);
			m_waiting = -1;
		}
		m_pad = now;
	}

	bool PadPage::TakePad()
	{
		FindPad();
		if (m_waiting < 0)
		{
			return false;
		}
		const uint32_t fresh = m_pad.pressed & ~m_before;
		m_before &= m_pad.pressed;
		if (fresh)
		{
			m_choice->Choose(m_waiting, __builtin_ctz(fresh));
			m_waiting = -1;
		}
		return true;
	}

	// ---- drawing

	void PadPage::Draw(Canvas& canvas, Items& items)
	{
		FindPad();
		m_parts.DrawHeading(canvas, m_layout.left, Say("CONTROLLER"),
			Say(m_choice ? "Choose an action, then press the button that you want for it"
						 : "Choose which button does what"));
		m_parts.DrawWindow(canvas, {PanelLeft(), kPageTop, m_layout.right, kPageBottom}, Say("IN A RACE"));
		if (!m_choice)
		{
			m_parts.din.DrawWrapped(canvas, Say("Connect a controller to choose its buttons."),
				(PanelLeft() + m_layout.right) / 2, 360, m_layout.right - PanelLeft() - 98, 19, 32, Align::kRound,
				kSoft);
		}
		DrawController(canvas, items);
	}

	void PadPage::DrawController(Canvas& canvas, Items& items)
	{
		const float left = m_layout.left, right = left + 400, middle = (left + right) / 2;
		m_parts.DrawWindow(canvas, {left, kPageTop, right, kPageBottom}, m_choice ? m_pad.name : Say("CONTROLLER"));
		const float shown = m_choice ? 1 : 120 / 255.f;
		m_parts.DrawPicture(
			canvas, "pad_front", middle, kFrontAt, m_parts.Find("pad_front").Height() * kPictureScale, shown);
		m_parts.DrawPicture(canvas, "pad_top", middle, kTopAt, m_parts.Find("pad_top").Height() * kPictureScale, shown);
		if (!m_choice)
		{
			return;
		}
		for (int button = 0; button < PadChoice::kButtons; ++button)
		{
			if (m_pad.pressed >> button & 1)
			{
				DrawMark(canvas, middle, button, 0xFFFFD24A);
			}
		}
		if (m_waiting >= 0)
		{
			DrawMark(canvas, middle, m_choice->ButtonOf(m_waiting), 0xFF46D7FF);
		}
		DrawStrength(canvas, items, {left + 18, 506, right - 18, 546});
		AddButton(canvas, items, {left + 18, 552, middle - 6, 606}, Say("RESET TO DEFAULT"),
			Say("All buttons of this controller as the game has them"), [this] { m_choice->Restore(); });
		canvas.Save();
		canvas.Fade(m_pad.canShake ? 1 : .5f);
		AddButton(canvas, items, {middle + 6, 552, right - 18, 606}, Say("TEST VIBRATION"),
			m_pad.canShake ? Say("Shakes the controller for a moment") : WhyNoShake(),
			[this] { m_pad.canShake ? m_kit.host.tryPadShake(m_options.PadShake()) : TellWhyNoShake(); });
		canvas.Restore();
	}

	std::string PadPage::WhyNoShake() const
	{
		return Say("iOS can't make this controller vibrate.");
	}

	void PadPage::TellWhyNoShake() const
	{
		m_kit.host.ask({Say("NO VIBRATION"), WhyNoShake(), {Say("OK")}, {}});
	}

	// How strongly it shakes, with the game's own slider. What goes for a controller that can't is faint, and says why.
	void PadPage::DrawStrength(Canvas& canvas, Items& items, const Box& area)
	{
		const int percent = m_options.PadShake();
		const float y = area.MiddleY(), lineFrom = area.left + 126;
		const float knob =
			lineFrom + kKnob + (area.right - lineFrom - 2 * kKnob) * float(percent) / float(Options::kMostShake);
		if (items.IsNextAimed())
		{
			m_parts.DrawEdge(canvas, area);
		}
		canvas.Save();
		canvas.Fade(m_pad.canShake ? 1 : .5f);
		m_parts.bold.DrawFitted(canvas, Say("VIBRATION"), area.left + 4, y + 5.5f, 15.5f, 112, Align::kFrom, kWhite);
		m_parts.DrawSlider(canvas, lineFrom, area.right, y, 1.1f, (knob - lineFrom) / (area.right - lineFrom));
		m_parts.DrawKnob(canvas, knob, y, 1.1f);
		m_parts.bold.Draw(
			canvas, percent ? std::to_string(percent) + "%" : Say("Off"), knob, y + 5.5f, 15.5f, Align::kRound, kWhite);
		canvas.Restore();
		if (!m_pad.canShake)
		{
			items.Add(area, WhyNoShake(), [this] { TellWhyNoShake(); });
			return;
		}
		Item& item = items.Add(area, Say("How strongly your controller vibrates. 100% is the same as on PC."), {});
		item.slideFrom = lineFrom + kKnob;
		item.slideTo = area.right - kKnob;
		item.slide = [this](float part)
		{
			SetStrength(int(std::lround(part * Options::kMostShake / Options::kShakeStep)) * Options::kShakeStep);
		};
		item.slid = [this]
		{
			m_kit.host.tryPadShake(m_options.PadShake());
		};
		item.higherFrom = 1e9f; // (no arrows: only a controller goes by steps)
		item.step = [this](int way)
		{
			if (SetStrength(m_options.PadShake() + way * Options::kShakeStep))
			{
				m_kit.host.tryPadShake(m_options.PadShake());
			}
		};
	}

	// Whether that changed it.
	bool PadPage::SetStrength(int percent)
	{
		const int wanted = std::clamp(percent, 0, Options::kMostShake);
		if (wanted == m_options.PadShake())
		{
			return false;
		}
		m_options.SetPadShake(wanted);
		return true;
	}

	// A ring round a button; of a stick or the D-pad also which way.
	void PadPage::DrawMark(Canvas& canvas, float middle, int button, Colour colour) const
	{
		const Spot spot = SpotOf(button);
		const Picture& picture = m_parts.Find(spot.isOnTop ? "pad_top" : "pad_front");
		const float x = middle + (spot.x - picture.Width() / 2) * kPictureScale;
		const float y = (spot.isOnTop ? kTopAt : kFrontAt) + (spot.y - picture.Height() / 2) * kPictureScale;
		const float radius = spot.radius * kPictureScale + 3;
		canvas.DrawRing(x, y, radius, 11, colour & 0x60FFFFFF);
		canvas.DrawRing(x, y, radius, 4, colour);
		const float way = kStickWay * kPictureScale;
		const int across = PadChoice::Across(button), down = PadChoice::Down(button);
		if (across || down)
		{
			canvas.FillCircle(x + float(across) * way, y + float(down) * way, 7, colour);
		}
	}

	// ---- the list of actions

	Box PadPage::ListArea() const
	{
		return {PanelLeft() + 4, 174, m_layout.right - 4, 620};
	}

	float PadPage::ListHeight() const
	{
		return m_choice ? PadChoice::kActions * kRowStep + kListEnd : 0;
	}

	void PadPage::DrawList(Canvas& canvas, Items& items)
	{
		if (!m_choice)
		{
			return;
		}
		float top = 10;
		for (int action = 0; action < PadChoice::kActions; ++action)
		{
			DrawRow(canvas, items, action, {14, top, ListArea().Width() - kScrollBar + 4, top + kRowHeight});
			top += kRowStep;
		}
	}

	void PadPage::DrawRow(Canvas& canvas, Items& items, int action, const Box& area)
	{
		const bool isWaiting = m_waiting == action;
		m_parts.DrawButton(canvas, area, isWaiting || items.IsNextDown());
		if (isWaiting || items.IsNextAimed())
		{
			m_parts.DrawEdge(canvas, area);
		}
		items.Add(area,
			Say("Then press the button on your controller. If it already did something, the two trade places."),
			[this, action, isWaiting]
			{
				m_waiting = isWaiting ? -1 : action;
				m_before = m_kit.host.pad().pressed;
			});
		const float middle = area.MiddleX(), y = area.MiddleY();
		m_parts.bold.DrawFitted(canvas, Capitals(PadChoice::NameOfAction(action)), area.left + 20, y + 5.5f, 15.5f,
			middle - area.left - 56, Align::kFrom, kWhite);
		if (m_choice->IsChanged(action))
		{
			m_parts.DrawPicture(canvas, "star", middle - 20, y, 20);
		}
		const std::string picture = isWaiting ? "" : m_choice->PictureOf(action);
		const std::string text = isWaiting ? Say("Press a button") : m_choice->NameOfButton(action);
		m_parts.DrawValue(
			canvas, {middle, area.top + 6, area.right - 12, area.bottom - 6}, picture.empty() ? text : "");
		if (!picture.empty())
		{
			m_parts.DrawPicture(
				canvas, picture, (middle + area.right - 12) / 2, y, m_parts.Find(picture).Height() * .95f);
		}
	}
} // namespace menu
