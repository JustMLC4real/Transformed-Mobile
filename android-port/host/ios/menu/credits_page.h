// The credits: as those of the game (its movie of them), with the makers of this version before them. menu_view.mm has
// them roll.
#pragma once
#include "page.h"

namespace menu
{
	class CreditsPage : public PageView
	{
	public:
		explicit CreditsPage(Kit& kit);

		void Draw(Canvas& canvas, Items& items) override;

		// The names are drawn a number of lines at a time, from the top left of the first of those.
		Box Area() const;
		void DrawLines(Canvas& canvas, int first, int count) const;

		int Count() const { return int(m_lines.size()); }

		static constexpr float kLineHeight = 31.46f; // as in the movie
		static constexpr float kSpeed = 120;         // units in a second

		// How far they have rolled: from where the first one comes in to where the last one is in the middle.
		static constexpr float kStart = -560;
		float End() const;
		// Where the area's top is then, down from the first line's.
		float TopAt(float position) const;

	private:
		std::vector<std::string> m_lines; // a heading has a > before it; before a second column is a tab
	};
} // namespace menu
