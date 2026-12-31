#include "button_page.h"
#include "words.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace menu
{
	namespace
	{
		// The row at the top: its buttons, and under them what there is to say.
		constexpr float kTop = 16;
		constexpr float kTopWindows = 84; // (the pause button of that layout is above it)
		constexpr float kWide = 240, kSettingWide = 350, kTall = 54, kGap = 14;
		constexpr float kStateWide = 84; // of a setting: whether it is on
		constexpr float kTextWide = 700, kTextTall = 40;

		constexpr float kLeastSize = .5f, kMostSize = 2;
		constexpr float kLeastPinch = 30; // how near two fingers count
		constexpr float kLeastTouch = 40; // round a small button

		float Apart(const std::vector<Finger>& fingers)
		{
			return std::max(kLeastPinch, std::hypot(fingers[0].x - fingers[1].x, fingers[0].y - fingers[1].y));
		}

		// One that reaches over the edge by itself can only go inwards.
		float Within(float value, float least, float most)
		{
			return std::max(std::min(least, 0.f), std::min(std::max(most, 0.f), value));
		}
	} // namespace

	void ButtonPage::Open()
	{
		m_places.emplace(m_options.Folder(), m_options.GetControls() == Controls::kWindows,
			m_options.GetControls() == Controls::kTilt);
		m_chosen = -1;
		m_held = Held::kNothing;
		m_isReady = false;
		m_pictures.clear();
		m_kit.host.buttonPictures(m_places->isWindows,
			[this, opened = ++m_opened](const std::string& folder)
			{
				if (opened != m_opened)
				{
					return;
				}
				for (int i = 0; i < m_places->MostCount(); ++i)
				{
					try
					{
						m_pictures.push_back(
							std::make_unique<Picture>(folder + "/" + ButtonPlaces::PictureOf(i) + ".png"));
					}
					catch (const std::runtime_error&)
					{
						m_pictures.push_back(nullptr);
					}
				}
				m_isReady = true;
			});
	}

	// ---- drawing

	void ButtonPage::Draw(Canvas& canvas, Items&)
	{
		if (!m_isReady)
		{
			return;
		}
		DrawTop(canvas);
		for (int i = m_places->First(); i < m_places->Count(); ++i)
		{
			const float x = X(i), y = Y(i);
			const Picture* const picture = m_pictures[size_t(i)].get();
			if (picture)
			{
				const float half = m_places->PictureSize(i, Width(), Height()) / 2;
				const float halfWide = half * picture->Width() / picture->Height();
				canvas.Draw(*picture, picture->Whole(), {x - halfWide, y - half, x + halfWide, y + half}, kWhite, true);
			}
			if (i == m_chosen || !picture)
			{
				canvas.DrawRing(x, y, Radius(i) + 5, 13, 0x5046D7FF);
				canvas.DrawRing(x, y, Radius(i) + 5, 3, 0xFFB8F4FF);
			}
		}
	}

	// What there is to choose for this layout. Only the Windows version has a button to look back; tilting has no
	// wheel.
	std::vector<ButtonPage::Held> ButtonPage::Settings() const
	{
		if (m_places->isTilt)
		{
			return {};
		}
		return m_places->isWindows ? std::vector<Held>{Held::kWheel, Held::kLookBack} : std::vector<Held>{Held::kWheel};
	}

	Box ButtonPage::PlaceOf(Held button) const
	{
		const float settings = float(Settings().size()) * (kSettingWide + kGap);
		const float top = m_layout.screen.top + (m_places->isWindows ? kTopWindows : kTop);
		float left = (Width() - settings - 2 * kWide - kGap) / 2, wide = kSettingWide;
		switch (button)
		{
		case Held::kWheel:
			break;
		case Held::kLookBack:
			left += kSettingWide + kGap;
			break;
		default:
			left += settings + (button == Held::kDone ? kWide + kGap : 0);
			wide = kWide;
		}
		return {left, top, left + wide, top + kTall};
	}

	void ButtonPage::DrawTop(Canvas& canvas)
	{
		for (const Held setting : Settings())
		{
			DrawSetting(canvas, setting);
		}
		DrawTopButton(canvas, Held::kReset, Say("RESET ALL"));
		DrawTopButton(canvas, Held::kDone, Say("DONE"));
		const std::string text =
			m_chosen < 0
				? Say("Drag a button to move it. Pinch it with two fingers to change its size.")
				: m_places->NameOf(m_chosen) + "  " + std::to_string(std::lround(m_places->size[m_chosen] * 100)) + "%";
		const float top = PlaceOf(Held::kDone).bottom + 10, middle = Width() / 2;
		m_parts.DrawValue(canvas, {middle - kTextWide / 2, top, middle + kTextWide / 2, top + kTextTall}, text);
	}

	void ButtonPage::DrawSetting(Canvas& canvas, Held setting)
	{
		const Box box = PlaceOf(setting);
		m_parts.DrawButton(canvas, box, m_held == setting && m_isOnHeld);
		const float state = box.right - 10 - kStateWide;
		const bool isOn = setting == Held::kWheel ? m_places->wheelStays : m_places->looksBack;
		m_parts.DrawValue(canvas, {state, box.top + 9, state + kStateWide, box.bottom - 9}, Say(isOn ? "On" : "Off"));
		m_parts.bold.DrawFitted(canvas, Say(setting == Held::kWheel ? "FIXED JOYSTICK" : "LOOK BACK BUTTON"),
			(box.left + state) / 2, box.MiddleY() + 6.5f, 17, state - box.left - 28, Align::kRound, kWhite);
	}

	void ButtonPage::DrawTopButton(Canvas& canvas, Held button, const std::string& label)
	{
		const Box box = PlaceOf(button);
		m_parts.DrawButton(canvas, box, button == Held::kDone || (m_held == button && m_isOnHeld));
		m_parts.bold.DrawFitted(
			canvas, label, box.MiddleX(), box.MiddleY() + 6.5f, 17, box.Width() - 28, Align::kRound, kWhite);
	}

	// ---- fingers

	void ButtonPage::FingersDown(const std::vector<Finger>& fingers)
	{
		if (!m_isReady)
		{
			return;
		}
		if (fingers.size() == 1)
		{
			m_held = At(fingers[0]);
			m_isOnHeld = true;
		}
		else if (fingers.size() == 2 && (m_held == Held::kButton || m_held == Held::kNothing))
		{
			StartPinch(fingers);
		}
		m_last = fingers[0];
	}

	void ButtonPage::FingersMoved(const std::vector<Finger>& fingers)
	{
		if (m_held == Held::kButton)
		{
			Move(fingers[0].x - m_last.x, fingers[0].y - m_last.y);
		}
		else if (m_held == Held::kPinch)
		{
			if (fingers.size() >= 2)
			{
				const float size = std::clamp(m_sizeForPinch * Apart(fingers), kLeastSize, kMostSize);
				m_places->size[m_chosen] = std::round(size * 100) / 100;
			}
		}
		else if (m_held != Held::kNothing)
		{
			m_isOnHeld = PlaceOf(m_held).Has(fingers[0].x, fingers[0].y);
		}
		m_last = fingers[0];
	}

	void ButtonPage::FingersUp(const std::vector<Finger>& fingers, bool isCancelled)
	{
		if (!m_isReady)
		{
			return;
		}
		if (m_held == Held::kPinch && fingers.size() < 2)
		{
			m_held = Held::kNothing; // the finger that is left doesn't drag it along
			MoveInside();
			m_places->Save();
		}
		if (!fingers.empty())
		{
			m_last = fingers[0];
		}
		else if (isCancelled)
		{
			m_held = Held::kNothing;
			m_places->Save();
		}
		else
		{
			LetGo();
		}
	}

	// Two fingers are for the button that one of them is on, else for the one that lies nearest between them.
	void ButtonPage::StartPinch(const std::vector<Finger>& fingers)
	{
		if (m_held == Held::kNothing)
		{
			const int touched = Nearest(fingers[1].x, fingers[1].y, 1);
			m_chosen = touched >= 0
						   ? touched
						   : Nearest((fingers[0].x + fingers[1].x) / 2, (fingers[0].y + fingers[1].y) / 2, 1e6f);
		}
		m_held = Held::kPinch;
		m_sizeForPinch = m_places->size[m_chosen] / Apart(fingers);
	}

	// The buttons of the game lie over those at the top, so one of them comes first.
	ButtonPage::Held ButtonPage::At(const Finger& finger)
	{
		const int touched = Nearest(finger.x, finger.y, 1);
		if (touched >= 0)
		{
			m_chosen = touched;
			return Held::kButton;
		}
		std::vector<Held> others = Settings();
		others.insert(others.end(), {Held::kReset, Held::kDone});
		for (const Held other : others)
		{
			if (PlaceOf(other).Has(finger.x, finger.y))
			{
				return other;
			}
		}
		m_chosen = -1;
		return Held::kNothing;
	}

	// Of those within reach, in times their own radius.
	int ButtonPage::Nearest(float x, float y, float reach) const
	{
		int nearest = -1;
		float least = 1e9f;
		for (int i = m_places->First(); i < m_places->Count(); ++i)
		{
			const float distance = std::hypot(x - X(i), y - Y(i));
			if (distance < std::max(Radius(i), kLeastTouch) * reach && distance < least)
			{
				least = distance;
				nearest = i;
			}
		}
		return nearest;
	}

	void ButtonPage::Move(float byX, float byY)
	{
		const float radius = Radius(m_chosen), x = X(m_chosen), y = Y(m_chosen);
		const Box& screen = m_layout.screen;
		m_places->Move(m_chosen, Within(byX, radius - x, screen.right - radius - x),
			Within(byY, screen.top + radius - y, screen.bottom - radius - y), Width(), Height());
	}

	// All of a button that has become too large for where it is.
	void ButtonPage::MoveInside()
	{
		const float radius = Radius(m_chosen), x = X(m_chosen), y = Y(m_chosen);
		const Box& screen = m_layout.screen;
		m_places->Move(m_chosen, std::max(radius, std::min(screen.right - radius, x)) - x,
			std::max(screen.top + radius, std::min(screen.bottom - radius, y)) - y, Width(), Height());
	}

	void ButtonPage::LetGo()
	{
		const Held held = m_held;
		m_held = Held::kNothing;
		if (held == Held::kNothing || !m_isOnHeld)
		{
			return;
		}
		if (held == Held::kLookBack)
		{
			m_places->looksBack = !m_places->looksBack;
			m_chosen = -1;
		}
		else if (held == Held::kWheel)
		{
			m_places->wheelStays = !m_places->wheelStays;
		}
		else if (held == Held::kReset)
		{
			m_places->Restore();
			m_chosen = -1;
		}
		m_places->Save();
		if (held == Held::kDone)
		{
			m_kit.host.show(Page::kSettings);
		}
	}
} // namespace menu
