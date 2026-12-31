// Where the touch buttons of one of the layouts are: their own places, and what the player made of them
// (button_page.h), which is kept in a file. The Android app has the same in ButtonPlaces.java.
#pragma once
#include <string>

namespace menu
{
	class ButtonPlaces
	{
	public:
		// As the game numbers them (TouchEdits.h).
		enum Button
		{
			kWheel,
			kDrift,
			kItem,
			kPause,
			kStunt,
			kLookBack,
			kButtons
		};

		// folder: where the files are.
		ButtonPlaces(const std::string& folder, bool isWindows, bool isTilt);

		const bool isWindows, isTilt;

		int First() const { return isTilt ? kWheel + 1 : kWheel; }

		int Count() const; // the number after which they end now

		int MostCount() const { return isWindows ? kButtons : kStunt; } // and at most: the last one can be left out

		// On a screen, in any measure. The radius is of a ring round it: the pictures have a rim that is empty but for
		// its glow.
		float X(int button, float width, float height) const;
		float Y(int button, float width, float height) const;
		float PictureSize(int button, float width, float height) const;
		float Radius(int button, float width, float height) const;
		void Move(int button, float byX, float byY, float width, float height);

		float size[kButtons]; // 1: its own size
		// The wheel doesn't come to the thumb. By itself it does in the mobile layout, and not in the Windows layout.
		bool wheelStays;
		bool looksBack; // the Windows layout has its button to look back

		void Restore();
		void Save() const;
		bool IsChanged() const;
		// For the game; ends with a space when there is anything.
		std::string Environment() const;

		std::string NameOf(int button) const;
		static std::string PictureOf(int button);

	private:
		struct Own;

		const Own& OwnOf(int button) const;
		bool IsChanged(int button) const;
		std::string Text(char separator) const;

		const std::string m_file;
		// From the button's own place, in widths and heights of the 16 : 9 area.
		float m_across[kButtons], m_down[kButtons];
	};
} // namespace menu
