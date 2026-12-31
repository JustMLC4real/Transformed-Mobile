// Which buttons of a controller do what: the player presses one on the controller itself.
#pragma once
#include "pad_choice.h"
#include "page.h"
#include <optional>

namespace menu
{
	class PadPage : public PageView
	{
	public:
		using PageView::PageView;

		void Open() override;
		void Draw(Canvas& canvas, Items& items) override;
		Box ListArea() const override;
		float ListHeight() const override;
		void DrawList(Canvas& canvas, Items& items) override;
		bool GoBack() override;

		bool BeginsInList() const override { return m_choice.has_value(); }

		// What the controller does now. True: that was meant for this page, and not for going through it.
		bool TakePad();

	private:
		float PanelLeft() const { return m_layout.left + 422; }

		void FindPad();
		void DrawController(Canvas& canvas, Items& items);
		void DrawStrength(Canvas& canvas, Items& items, const Box& area);
		void DrawMark(Canvas& canvas, float middle, int button, Colour colour) const;
		void DrawRow(Canvas& canvas, Items& items, int action, const Box& area);
		bool SetStrength(int percent);
		std::string WhyNoShake() const;
		void TellWhyNoShake() const;

		Pad m_pad;
		std::optional<PadChoice> m_choice; // nothing without a controller
		int m_waiting = -1;                // the action that waits for a button
		uint32_t m_before = 0; // what was held when it began to wait: those don't count until they have been let go
	};
} // namespace menu
