// The game's touch buttons as they are over a race, but over the menu's background: the player drags them to where they
// are to be, and pinches them to make them larger or smaller.
#pragma once
#include "button_places.h"
#include "page.h"
#include <optional>

namespace menu
{
	struct Finger
	{
		float x, y;
	};

	class ButtonPage : public PageView
	{
	public:
		using PageView::PageView;

		void Open() override; // for the touch controls that are chosen now
		void Draw(Canvas& canvas, Items& items) override;

		// All fingers that are on the screen, in the order in which they came.
		void FingersDown(const std::vector<Finger>& fingers);
		void FingersMoved(const std::vector<Finger>& fingers);
		// fingers: those that are left. isCancelled: what they did doesn't count.
		void FingersUp(const std::vector<Finger>& fingers, bool isCancelled);

		bool IsReady() const { return m_isReady; }

	private:
		// What a finger is on.
		enum class Held
		{
			kNothing,
			kButton,
			kPinch,
			kWheel,
			kLookBack,
			kReset,
			kDone
		};

		float Width() const { return m_layout.screen.Width(); }

		float Height() const { return m_layout.screen.Height(); }

		float X(int button) const { return m_places->X(button, Width(), Height()); }

		float Y(int button) const { return m_places->Y(button, Width(), Height()) + m_layout.screen.top; }

		float Radius(int button) const { return m_places->Radius(button, Width(), Height()); }

		std::vector<Held> Settings() const;
		Box PlaceOf(Held button) const;
		void DrawTop(Canvas& canvas);
		void DrawSetting(Canvas& canvas, Held setting);
		void DrawTopButton(Canvas& canvas, Held button, const std::string& label);
		Held At(const Finger& finger);
		int Nearest(float x, float y, float reach) const;
		void StartPinch(const std::vector<Finger>& fingers);
		void Move(float byX, float byY);
		void MoveInside();
		void LetGo();

		std::optional<ButtonPlaces> m_places;
		std::vector<std::unique_ptr<Picture>>
			m_pictures;         // one that can't be made is left out: its ring is drawn all the same
		bool m_isReady = false; // (they take a moment the first time)
		int m_opened = 0;
		int m_chosen = -1;
		Held m_held = Held::kNothing;
		bool m_isOnHeld = false; // the finger hasn't slid off it
		Finger m_last = {};
		float m_sizeForPinch = 1; // of the button that is pinched: its size for two fingers that are 1 apart
	};
} // namespace menu
