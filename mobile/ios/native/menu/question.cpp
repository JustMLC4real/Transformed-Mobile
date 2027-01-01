#include "question.h"
#include <algorithm>
#include <chrono>

namespace menu
{
	namespace
	{
		constexpr float kHalfWidth = 330, kButtonHeight = 42;

		// A question that the player types the answer to. It is at the top, where the keyboard leaves it in sight.
		void DrawTyping(Canvas& canvas, const Parts& parts, const Layout& layout, const Question& question, Items& items,
			const std::function<void(int)>& answer)
		{
			constexpr float kTop = 18, kHeight = 208, kFieldTop = 66, kFieldHeight = 50, kInside = 34, kSpace = 12;
			constexpr float kTextHeight = 20, kTextRoom = 2 * kHalfWidth - 110, kCursorWidth = 2.5f;
			const float middle = layout.screen.MiddleX(), left = middle - kHalfWidth, right = middle + kHalfWidth;
			const float top = layout.screen.top + kTop, bottom = top + kHeight;
			parts.DrawWindow(canvas, {left, top, right, bottom}, question.title);
			const Box field = {left + kInside, top + kFieldTop, right - kInside, top + kFieldTop + kFieldHeight};
			if (items.IsNextAimed())
			{
				parts.DrawEdge(canvas, field);
			}
			items.Add(field, "", question.typeOn);
			parts.DrawValue(canvas, field, "");
			const std::string typed = parts.din.Known(question.typed());
			parts.din.DrawFitted(canvas, typed, middle, field.bottom - 16, kTextHeight, kTextRoom, Align::kRound, kWhite);
			if (IsCursorShown())
			{
				const float end = middle + std::min(parts.din.Width(typed, kTextHeight), kTextRoom) / 2 + 5;
				canvas.Fill({end, field.top + 11, end + kCursorWidth, field.bottom - 11}, kWhite);
			}
			const int count = int(question.buttons.size());
			const float width = (field.Width() - float(count - 1) * kSpace) / float(count);
			for (int i = 0; i < count; ++i)
			{
				const float buttonLeft = field.left + float(i) * (width + kSpace);
				const Box button = {buttonLeft, bottom - 24 - kButtonHeight, buttonLeft + width, bottom - 24};
				const bool isLit = items.usesPad ? items.IsNextAimed() : i == 0;
				parts.DrawButtonWithText(canvas, button, question.buttons[size_t(i)], 17, isLit || items.IsNextDown());
				items.Add(button, "", [answer, i] { answer(i); });
			}
		}
	} // namespace

	bool IsCursorShown()
	{
		const auto now = std::chrono::steady_clock::now().time_since_epoch();
		return std::chrono::duration_cast<std::chrono::milliseconds>(now).count() / kCursorBlink % 2 == 0;
	}

	void DrawQuestion(Canvas& canvas, const Parts& parts, const Layout& layout, const Question& question, Items& items,
		const std::function<void(int)>& answer)
	{
		if (question.typed)
		{
			DrawTyping(canvas, parts, layout, question, items, answer);
			return;
		}
		constexpr float kTextRoom = 2 * kHalfWidth - 80, kTextHeight = 18, kLineHeight = 27;
		constexpr float kButtonStep = 56, kMiddle = 360;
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
			const bool isLit = items.usesPad ? items.IsNextAimed() : i == 0;
			parts.DrawButtonWithText(canvas, {left + 34, buttonTop, right - 34, buttonTop + kButtonHeight},
				question.buttons[size_t(i)], 17, isLit || items.IsNextDown());
			items.Add({left + 34, buttonTop, right - 34, buttonTop + kButtonHeight}, "", [answer, i] { answer(i); });
		}
	}
} // namespace menu
