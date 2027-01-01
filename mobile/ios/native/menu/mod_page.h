// One mod: its pictures, what its maker says about it, and getting it, turning it on or off, or removing it.
#pragma once
#include "page.h"

namespace menu
{
	class ModPage : public PageView
	{
	public:
		using PageView::PageView;

		void Show(const mods::ModPointer& mod);
		void Draw(Canvas& canvas, Items& items) override;
		Box ListArea() const override;
		float ListHeight() const override;
		void DrawList(Canvas& canvas, Items& items) override;
		Box ListBar() const override;
		bool GoBack() override; // from the picture on the whole screen

		bool HasWholeScreen() const { return m_isLarge; }

		int PictureItem() const { return m_pictureItem; } // where a controller goes back to from the whole screen

	private:
		float PanelWidth() const; // of the one on the left
		std::string About() const;
		void DrawPicture(Canvas& canvas, Items& items, const Box& area);
		void DrawLargePicture(Canvas& canvas, Items& items);
		void DrawArrows(Canvas& canvas, Items& items, float left, float right, float bottom, bool isLit);
		void DrawArrow(Canvas& canvas, Items& items, float left, float y, int way, bool isLit);
		void ShowNext(int way);
		void DrawMainButton(Canvas& canvas, Items& items, const mods::Details* page, float left, float right, float pictureBottom);
		void DrawState(Canvas& canvas, const std::string& state, float left, float right, float below, Colour colour) const;
		void Choose(const mods::Details& page);
		void Turn(bool on);
		void AskToDelete();

		mods::ModPointer m_mod;
		size_t m_number = 0;     // of the picture that is shown
		bool m_isLarge = false; // it has the whole screen
		int m_pictureItem = 0;
	};
} // namespace menu
