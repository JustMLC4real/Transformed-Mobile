#include "button_places.h"
#include "words.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <unistd.h>

namespace menu
{
	enum class Side
	{
		kLeft,
		kMiddle,
		kRight
	};

	// Where a button hangs, in heights of the 16 : 9 area: from the sides of the screen to its middle, and how large.
	struct ButtonPlaces::Own
	{
		Side side;
		bool isBottom;
		float x, y, size;
	};

	namespace
	{
		constexpr float kAspect = 16 / 9.f; // of the area in which the changes are counted
		const char* const kPictures[] = {"wheel", "drift", "item", "pause", "stunt", "lookback"};
		const char *const kWheelStays = "wheelstays", *const kWheelComes = "wheelcomes",
						  *const kLooksBack = "looksback";

		float AreaHeight(float width, float height)
		{
			return std::min(height, width / kAspect);
		}

		std::string FileOf(bool isWindows, bool isTilt)
		{
			return isTilt ? "/buttons_tilt.txt" : isWindows ? "/buttons_windows.txt" : "/buttons_mobile.txt";
		}
	} // namespace

	const ButtonPlaces::Own& ButtonPlaces::OwnOf(int button) const
	{
		// (as in the game's TouchLayout.h)
		static const Own kMobile[] = {{Side::kLeft, true, .211f, .172f, .3453f},
			{Side::kRight, true, .2f, .178f, .3453f}, {Side::kRight, true, .414f, .3193f, .1876f},
			{Side::kRight, false, .0987f, .0926f, .1773f}};
		static const Own kTiltItem = {Side::kLeft, true, .1411f, .1958f, .1876f};
		// (read from the game, which has them in its own files: hudsetup.zml, and the pictures in hud_elements)
		static const Own kWindows[] = {{Side::kLeft, true, .182f, .2069f, .2569f},
			{Side::kRight, true, .1181f, .1467f, .1278f}, {Side::kRight, true, .2421f, .1467f, .1278f},
			{Side::kMiddle, true, .0016f, .0486f, .1069f}, {Side::kRight, true, .1106f, .2665f, .1176f},
			{Side::kRight, true, .2204f, .2583f, .1069f}};
		// (its item button is two when tilting, to throw forward and back; the other one goes along with this one)
		static const Own kWindowsTiltItem = {Side::kLeft, true, .1112f, .2407f, .1278f};
		if (isTilt && button == kItem)
		{
			return isWindows ? kWindowsTiltItem : kTiltItem;
		}
		return (isWindows ? kWindows : kMobile)[button];
	}

	ButtonPlaces::ButtonPlaces(const std::string& folder, bool isWindowsLayout, bool isTilting)
		: isWindows(isWindowsLayout), isTilt(isTilting), m_file(folder + FileOf(isWindowsLayout, isTilting))
	{
		Restore();
		std::ifstream file(m_file);
		for (std::string line; std::getline(file, line);)
		{
			int button = 0;
			float across = 0, down = 0, its = 1;
			if (line == kWheelStays || line == kWheelComes)
			{
				wheelStays = line == kWheelStays;
			}
			else if (line == kLooksBack)
			{
				looksBack = true;
			}
			else if (sscanf(line.c_str(), "%d:%f:%f:%f", &button, &across, &down, &its) == 4 && button >= 0 &&
					 button < kButtons)
			{
				m_across[button] = across;
				m_down[button] = down;
				size[button] = its;
			}
		}
	}

	int ButtonPlaces::Count() const
	{
		return isWindows && !looksBack ? kLookBack : MostCount();
	}

	float ButtonPlaces::X(int button, float width, float height) const
	{
		const Own& own = OwnOf(button);
		const float high = AreaHeight(width, height);
		const float from = own.side == Side::kLeft ? 0 : own.side == Side::kMiddle ? width / 2 : width;
		return from + (own.side == Side::kRight ? -own.x : own.x) * high + m_across[button] * high * kAspect;
	}

	float ButtonPlaces::Y(int button, float width, float height) const
	{
		const Own& own = OwnOf(button);
		const float high = AreaHeight(width, height);
		return (own.isBottom ? height - own.y * high : own.y * high) + m_down[button] * high;
	}

	float ButtonPlaces::PictureSize(int button, float width, float height) const
	{
		return OwnOf(button).size * size[button] * AreaHeight(width, height);
	}

	float ButtonPlaces::Radius(int button, float width, float height) const
	{
		return PictureSize(button, width, height) / 2 * (isWindows ? .92f : .85f);
	}

	void ButtonPlaces::Move(int button, float byX, float byY, float width, float height)
	{
		const float high = AreaHeight(width, height);
		m_across[button] += byX / (high * kAspect);
		m_down[button] += byY / high;
	}

	// ---- what the player changed

	void ButtonPlaces::Restore()
	{
		std::fill_n(m_across, kButtons, 0.f);
		std::fill_n(m_down, kButtons, 0.f);
		std::fill_n(size, kButtons, 1.f);
		wheelStays = isWindows;
		looksBack = false;
	}

	bool ButtonPlaces::IsChanged(int button) const
	{
		return m_across[button] != 0 || m_down[button] != 0 || size[button] != 1;
	}

	bool ButtonPlaces::IsChanged() const
	{
		return !Text(' ').empty() || wheelStays != isWindows || looksBack;
	}

	// "button:across:down:size" of each that was changed.
	std::string ButtonPlaces::Text(char separator) const
	{
		std::string text;
		for (int i = 0; i < kButtons; ++i)
		{
			if (IsChanged(i))
			{
				char part[64];
				snprintf(part, sizeof(part), "%d:%.4f:%.4f:%.3f", i, m_across[i], m_down[i], size[i]);
				text += (text.empty() ? "" : std::string(1, separator)) + part;
			}
		}
		return text;
	}

	void ButtonPlaces::Save() const
	{
		if (!IsChanged())
		{
			unlink(m_file.c_str());
			return;
		}
		std::ofstream file(m_file);
		file << Text('\n') << '\n';
		if (wheelStays != isWindows)
		{
			file << (wheelStays ? kWheelStays : kWheelComes) << '\n';
		}
		if (looksBack)
		{
			file << kLooksBack << '\n';
		}
	}

	std::string ButtonPlaces::Environment() const
	{
		const std::string places = Text(';');
		std::string text = places.empty() ? "" : "SART_BUTTONS=" + places + " ";
		text += wheelStays == isWindows ? "" : wheelStays ? "SART_WHEELSTAYS=1 " : "SART_WHEELSTAYS=0 ";
		return text + (looksBack ? "SART_LOOKBACK=1 " : "");
	}

	std::string ButtonPlaces::NameOf(int button) const
	{
		static const char* const kNames[] = {"Steering wheel", "Drift", "Item", "Pause", "Stunts", "Look back"};
		return Say(button == kDrift && !isWindows ? "Drift and stunts" : kNames[button]);
	}

	std::string ButtonPlaces::PictureOf(int button)
	{
		return kPictures[button];
	}
} // namespace menu
