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
		void AddTab(Canvas& canvas, Items& items, int number, const std::string& text, const std::string& picture,
			const std::string& help, std::function<void()> press) const;
	};
} // namespace menu
