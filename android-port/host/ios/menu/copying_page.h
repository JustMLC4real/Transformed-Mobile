// While the player's files are copied: how far it is, and the slot machine of the game's loading screen beside it. The machine and
// the icon that turns move all the time, so they are views of their own (slot_machine_view.h).
#pragma once
#include "page.h"
#include "slot_machine.h"

namespace menu
{
	class CopyingPage : public PageView
	{
	public:
		CopyingPage(Kit& kit, SlotMachine& slotMachine) : PageView(kit), m_slotMachine(slotMachine) {}

		void Draw(Canvas& canvas, Items& items) override;

		Box SlotMachineArea() const;
		Box IconArea() const; // the game's saving icon

	private:
		float PanelWidth() const;
		float SlotMachineScale() const;
		Box Panel() const;
		void DrawPlain(Canvas& canvas) const;
		void DrawProgress(Canvas& canvas) const;

		SlotMachine& m_slotMachine;
	};
} // namespace menu
