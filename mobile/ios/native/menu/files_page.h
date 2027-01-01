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
			std::string name, about;
			bool isChosen, isThere, isNeeded;
		};

		void DrawVersion(Canvas& canvas, Items& items, float left, float right, const Version& version) const;
		void DrawSaveButtons(Canvas& canvas, Items& items) const;
		void DrawDeletesCopies(Canvas& canvas, Items& items, float middle, float half) const;
		void AskToDelete() const;
		std::string Message() const;
	};
} // namespace menu
