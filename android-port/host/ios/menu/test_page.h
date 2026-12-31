// The device's test: how it works, and what it found for each level.
#pragma once
#include "device_test.h"
#include "page.h"

namespace menu
{
	class TestPage : public PageView
	{
	public:
		using PageView::PageView;

		void Draw(Canvas& canvas, Items& items) override;

	private:
		void DrawExplanation(Canvas& canvas, Items& items, float left, float right, bool isFirstTime) const;
		void DrawResult(Canvas& canvas, Items& items, float left, float right, const DeviceTest& test) const;
		void DrawLevel(
			Canvas& canvas, int level, float left, float top, float right, float numbersX, bool isBest, int steadyRate) const;
		void DrawChoice(Canvas& canvas, Items& items, int level, float top, float right) const;
	};
} // namespace menu
