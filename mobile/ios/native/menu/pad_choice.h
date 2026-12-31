// Which buttons of a controller do what in a race, as the player wants it. Each kind of controller has a choice of its
// own. In the game's menus the buttons stay as they are. The Android app has the same in PadChoice.java.
#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace menu
{
	class PadChoice
	{
	public:
		// A button is a number: 0 to 15 are XInput's bits, then come the triggers and the ways of the sticks. The
		// game's side (windows/pad_buttons.h) has the same order, also of the actions.
		static constexpr int kLeftBumper = 8, kRightBumper = 9, kLeftTrigger = 16, kRightTrigger = 17, kSticks = 18,
							 kButtons = 26;
		static constexpr int kActions = 13;

		// folder: where the choices are kept. key: of this kind of controller.
		PadChoice(const std::string& folder, const std::string& key, bool isSony);

		// For the game: the button of each action, or -1 where it is the game's own.
		const std::array<int, kActions>& ForGame() const { return m_chosen; }

		int ButtonOf(int action) const;

		bool IsChanged(int action) const { return m_chosen[size_t(action)] >= 0; }

		// The action that had this button gets the one that this action had.
		void Choose(int action, int button);
		void Restore();

		static std::string NameOfAction(int action);
		// A picture of an Xbox controller's button, or nothing where a name says more.
		std::string PictureOf(int action) const;
		std::string NameOfButton(int action) const; // as it stands on the controller

		// Which way a button of the D-pad or of a stick goes: 1 is to the right or down, 0 neither way.
		static int Across(int button);
		static int Down(int button);

	private:
		void Put(int action, int button);
		void Save() const;

		const std::string m_file, m_key;
		const bool m_isSony;
		std::array<int, kActions> m_chosen;
	};
} // namespace menu
