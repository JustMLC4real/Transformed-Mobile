// The question that is over the page, as the game's warnings.
#pragma once
#include "page.h"

namespace menu
{
	// answer: gets the number of the button that was pressed.
	void DrawQuestion(Canvas& canvas, const Parts& parts, const Layout& layout, const Question& question, Items& items,
		const std::function<void(int)>& answer);
} // namespace menu
