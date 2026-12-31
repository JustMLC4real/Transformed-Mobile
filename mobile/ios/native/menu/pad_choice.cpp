#include "pad_choice.h"
#include "words.h"
#include <fstream>
#include <map>
#include <sstream>

namespace menu
{
	namespace
	{
		constexpr int kAsTheGame = -1;
		// What the game has for each action.
		constexpr int kOwn[PadChoice::kActions] = {17, 16, 12, 14, 25, 24, 22, 23, 18, 19, 21, 20, 4};

		// A line for each kind of controller: its key, a tab, and the buttons.
		std::map<std::string, std::string> ReadAll(const std::string& path)
		{
			std::map<std::string, std::string> all;
			std::ifstream file(path);
			for (std::string line; std::getline(file, line);)
			{
				const size_t tab = line.find('\t');
				if (tab != std::string::npos)
				{
					all[line.substr(0, tab)] = line.substr(tab + 1);
				}
			}
			return all;
		}
	} // namespace

	PadChoice::PadChoice(const std::string& folder, const std::string& key, bool isSony)
		: m_file(folder + "/pads.txt"), m_key(key), m_isSony(isSony)
	{
		m_chosen.fill(kAsTheGame);
		std::istringstream kept(ReadAll(m_file)[key]);
		for (int& button : m_chosen)
		{
			int its = kAsTheGame;
			button = kept >> its && its < kButtons ? its : kAsTheGame;
		}
	}

	void PadChoice::Save() const
	{
		std::map<std::string, std::string> all = ReadAll(m_file);
		std::string text;
		bool isChanged = false;
		for (const int button : m_chosen)
		{
			text += std::to_string(button) + " ";
			isChanged |= button != kAsTheGame;
		}
		all[m_key] = text;
		if (!isChanged)
		{
			all.erase(m_key);
		}
		std::ofstream file(m_file);
		for (const auto& [key, buttons] : all)
		{
			file << key << '\t' << buttons << '\n';
		}
	}

	int PadChoice::ButtonOf(int action) const
	{
		return IsChanged(action) ? m_chosen[size_t(action)] : kOwn[action];
	}

	void PadChoice::Choose(int action, int button)
	{
		const int before = ButtonOf(action);
		for (int other = 0; other < kActions; ++other)
		{
			if (other != action && ButtonOf(other) == button)
			{
				Put(other, before);
			}
		}
		Put(action, button);
		Save();
	}

	void PadChoice::Put(int action, int button)
	{
		m_chosen[size_t(action)] = button == kOwn[action] ? kAsTheGame : button;
	}

	void PadChoice::Restore()
	{
		m_chosen.fill(kAsTheGame);
		Save();
	}

	int PadChoice::Across(int button)
	{
		constexpr int kPad[] = {0, 0, -1, 1}, kStick[] = {-1, 1, 0, 0};
		return button < 4 ? kPad[button] : button >= kSticks ? kStick[(button - kSticks) % 4] : 0;
	}

	int PadChoice::Down(int button)
	{
		constexpr int kPad[] = {-1, 1, 0, 0}, kStick[] = {0, 0, 1, -1};
		return button < 4 ? kPad[button] : button >= kSticks ? kStick[(button - kSticks) % 4] : 0;
	}

	// ---- words

	std::string PadChoice::NameOfAction(int action)
	{
		static const char* const kNames[] = {"Accelerate", "Brake and drift", "Use item", "Look back", "Stunt up",
			"Stunt down", "Stunt left", "Stunt right", "Steer left", "Steer right", "Aim or fly up", "Aim or fly down",
			"Pause"};
		return Say(kNames[action]);
	}

	std::string PadChoice::PictureOf(int action) const
	{
		static const char* const kPictures[kSticks] = {"", "", "", "", "pad_start", "pad_back", "", "", "pad_lb",
			"pad_rb", "", "", "pad_a", "pad_b", "pad_x", "pad_y", "pad_lt", "pad_rt"};
		const int button = ButtonOf(action);
		return m_isSony || button >= kSticks ? "" : kPictures[button];
	}

	std::string PadChoice::NameOfButton(int action) const
	{
		static const char* const kWays[] = {"Left stick left", "Left stick right", "Left stick down", "Left stick up",
			"Right stick left", "Right stick right", "Right stick down", "Right stick up"};
		static const char* const kPadWays[] = {"D-pad up", "D-pad down", "D-pad left", "D-pad right"};
		static const char* const kXbox[] = {
			"START", "SELECT", "L3", "R3", "LB", "RB", "", "", "A", "B", "X", "Y", "LT", "RT"};
		static const char* const kSony[] = {
			"START", "SELECT", "L3", "R3", "L1", "R1", "", "", "Cross", "Circle", "Square", "Triangle", "L2", "R2"};
		const int button = ButtonOf(action);
		if (button >= kSticks)
		{
			return Say(kWays[button - kSticks]);
		}
		if (button < 4)
		{
			return Say(kPadWays[button]);
		}
		const char* const name = (m_isSony ? kSony : kXbox)[button - 4];
		return m_isSony && button >= 12 && button < kLeftTrigger ? Say(name) : name;
	}
} // namespace menu
