#include "page.h"
#include "words.h"
#include <algorithm>

namespace menu
{
	namespace
	{
		constexpr float kHeight = 720, kLeastWidth = 1280;
		constexpr float kMargin = 64, kMarginBesideCutout = 24;
	} // namespace

	Layout::Layout(float width, float height, float first, float second)
	{
		unit = std::min(height / kHeight, width / kLeastWidth);
		const float above = (height / unit - kHeight) / 2;
		screen = {0, -above, width / unit, kHeight + above};
		const auto margin = [&](float taken)
		{
			return std::max(kMargin, taken ? taken / unit + kMarginBesideCutout : 0);
		};
		left = margin(first);
		right = screen.right - margin(second);
	}

	std::string Pad::NameOfPress() const
	{
		return isSony ? Say("Cross") : "A";
	}

	Item& Items::Add(const Box& area, const std::string& help, std::function<void()> press)
	{
		Item item;
		item.area = area;
		item.help = help;
		item.press = std::move(press);
		all.push_back(std::move(item));
		return all.back();
	}

	void PageView::AddButton(Canvas& canvas, Items& items, const Box& area, const std::string& text,
		const std::string& help, std::function<void()> press, bool isLit, float high) const
	{
		m_parts.DrawButton(canvas, area, isLit, items.IsNextDown());
		if (items.IsNextAimed() || items.IsNextDown() || (isLit && !items.usesPad))
		{
			m_parts.DrawEdge(canvas, area);
		}
		m_parts.bold.DrawFitted(
			canvas, text, area.MiddleX(), area.MiddleY() + high * .38f, high, area.Width() - 26, Align::kRound, kWhite);
		items.Add(area, help, std::move(press));
	}

	float PageView::HeightOfTexts(const std::vector<std::string>& texts, float high, float room) const
	{
		float height = high;
		for (const std::string& text : texts)
		{
			height = std::min(height, high * room / m_parts.bold.Width(text, high));
		}
		return height;
	}

	void PageView::AddChoice(Canvas& canvas, Items& items, const Box& area, const std::string& name,
		const std::string& value, float valueWidth, const std::string& help, std::function<void()> press) const
	{
		m_parts.DrawButton(canvas, area, false, items.IsNextDown());
		if (items.IsNextAimed())
		{
			m_parts.DrawEdge(canvas, area);
		}
		const float valueLeft = area.right - 8 - valueWidth;
		m_parts.DrawValue(canvas, {valueLeft, area.top + 7, area.right - 8, area.bottom - 7}, value);
		m_parts.bold.DrawFitted(
			canvas, name, area.left + 18, area.MiddleY() + 6, 15, valueLeft - area.left - 30, Align::kFrom, kWhite);
		items.Add(area, help, std::move(press));
	}
} // namespace menu
