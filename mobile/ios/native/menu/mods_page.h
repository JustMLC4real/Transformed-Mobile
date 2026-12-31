// The mods that players put on GameBanana, or those on the device: a picture of each, which opens its page (mod_page.h).
#pragma once
#include "page.h"

namespace menu
{
	class ModsPage : public PageView
	{
	public:
		using PageView::PageView;

		void Draw(Canvas& canvas, Items& items) override;
		Box ListArea() const override;
		float ListHeight() const override;
		void DrawList(Canvas& canvas, Items& items) override;
		Box ListBar() const override;

		float ListStart() const override { return m_start; }

		bool IsInPieces() const override { return true; }

		std::string LookOf(const Box& part) const override;

		bool BeginsInList() const override { return ListHeight() > 0; }

		void BeginAt(float down) { m_start = down; } // how far its list is when the page is shown

		int Opened() const { return m_opened; } // the one whose page was open, for a controller to go back to

	private:
		void DrawNothing(Canvas& canvas, Items& items) const;
		void DrawCard(Canvas& canvas, const mods::Mod& mod, const Box& area) const;

		struct Grid
		{
			int columns;
			float width, height; // of a card
		};

		Grid CardGrid() const;
		Box CardArea(const Grid& grid, int number) const; // in the list

		float m_start = 0;
		int m_opened = 0;
	};
} // namespace menu
