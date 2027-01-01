// The main page: the logo (menu_view.mm has it come in), and the tabs.
#pragma once
#include "page.h"

namespace menu
{
	class HomePage : public PageView
	{
	public:
		using PageView::PageView;

		void Draw(Canvas& canvas, Items& items) override;

		static constexpr float kLogoY = 268;
		float LogoHeight() const;

	private:
		struct Row // of tabs: where it begins, how far each is from the one before, and how high their names are
		{
			float left, step, nameHeight;
		};

		static constexpr int kTabs = 4;

		float HeightOfButtonTexts(const std::vector<std::string>& texts) const;
		Row RowOf(const std::string (&names)[kTabs]) const;
		void AddTab(Canvas& canvas, Items& items, const Row& row, int number, const std::string& text,
			const std::string& picture, const std::string& help, std::function<void()> press) const;
	};
} // namespace menu
