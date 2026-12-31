// The game's files: where they come from, and whether they are there; and the player's progress as a file.
#pragma once
#include "page.h"

namespace menu
{
	class FilesPage : public PageView
	{
	public:
		using PageView::PageView;

		void Draw(Canvas& canvas, Items& items) override;

	private:
		struct Version
		{
			std::string name, about, button, help;
			bool isThere, isNeeded;
			std::function<void()> choose;
		};

		void DrawVersion(Canvas& canvas, Items& items, float left, float right, const Version& version) const;
		std::string Message() const;
	};
} // namespace menu
