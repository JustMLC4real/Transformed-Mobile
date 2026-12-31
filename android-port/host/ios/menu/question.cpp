#include "question.h"
#include <algorithm>

namespace menu
{
	void DrawQuestion(Canvas& canvas, const Parts& parts, const Layout& layout, const Question& question, Items& items,
		const std::function<void(int)>& answer)
	{
		constexpr float kHalfWidth = 330, kTextRoom = 2 * kHalfWidth - 80, kTextHeight = 18, kLineHeight = 27;
		constexpr float kButtonStep = 56, kButtonHeight = 42, kMiddle = 360;
		const float middle = layout.screen.MiddleX(), left = middle - kHalfWidth, right = middle + kHalfWidth;
		const int count = int(question.buttons.size());
		const float textHeight = parts.din.HeightWrapped(question.text, kTextRoom, kTextHeight, kLineHeight);
		const float high = std::max(330.f, 86 + textHeight + 26 + float(count) * kButtonStep + 16);
		const float top = kMiddle - high / 2, bottom = top + high;
		parts.DrawWindow(canvas, {left, top, right, bottom}, question.title);
		parts.din.DrawWrapped(
			canvas, question.text, middle, top + 86, kTextRoom, kTextHeight, kLineHeight, Align::kRound, kWhite);
		for (int i = 0; i < count; ++i)
		{
			const float buttonTop = bottom - 24 - float(count - i) * kButtonStep + 8;
			const bool isLit = items.aimed < 0 ? i == 0 : items.IsNextAimed();
			parts.DrawButtonWithText(canvas, {left + 34, buttonTop, right - 34, buttonTop + kButtonHeight},
				question.buttons[size_t(i)], 17, isLit || items.IsNextDown());
			items.Add({left + 34, buttonTop, right - 34, buttonTop + kButtonHeight}, "", [answer, i] { answer(i); });
		}
	}
} // namespace menu
