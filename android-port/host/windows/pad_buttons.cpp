#include "windows/pad_buttons.h"
#include <algorithm>

namespace
{
	const int kLeftTrigger = 16, kRightTrigger = 17, kSticks = 18, kButtons = kSticks + 8;
	const int kStart = 4, kLeftShoulder = 8, kRightShoulder = 9, kA = 12, kX = 14;
	const int kLeftX = kSticks, kLeftY = kSticks + 2, kRightX = kSticks + 4,
			  kRightY = kSticks + 6; // less; one on is more
	const float kIsPressed = 0.5f;

	// Which button the game has for an action (g_ControlMappings_Default in ControlScheme.cpp).
	int GamesOwn(int action, bool isOtherStyle)
	{
		static const int kOwn[PadButtons::kActions] = {kRightTrigger, kLeftTrigger, kA, kX, kRightY + 1, kRightY,
			kRightX, kRightX + 1, kLeftX, kLeftX + 1, kLeftY + 1, kLeftY, kStart};
		static const int kOther[] = {kRightShoulder, kLeftShoulder, kX, kA};
		return isOtherStyle && action <= PadButtons::kLookBack ? kOther[action] : kOwn[action];
	}

	float Read(const PadValues& pad, int button)
	{
		if (button < kLeftTrigger)
		{
			return pad.buttons >> button & 1;
		}
		if (button < kSticks)
		{
			return pad.triggers[button - kLeftTrigger];
		}
		const float value = pad.sticks[(button - kSticks) / 2];
		return std::max(0.0f, (button - kSticks) % 2 ? value : -value);
	}
} // namespace

void PadButtons::Choose(const int* buttons)
{
	std::copy(buttons, buttons + kActions, m_buttons);
	m_isUsed = std::any_of(buttons, buttons + kActions, [](int button) { return button != kAsTheGame; });
}

PadValues PadButtons::Apply(const PadValues& pad, bool isOtherStyle) const
{
	if (!m_isUsed)
	{
		return pad;
	}
	float seen[kButtons];
	for (int i = 0; i < kButtons; ++i)
	{
		seen[i] = Read(pad, i);
	}
	// Of the buttons that are the game's or the player's for something, only that counts.
	float pressed[kActions];
	for (int action = 0; action < kActions; ++action)
	{
		const int button = m_buttons[action] == kAsTheGame ? GamesOwn(action, isOtherStyle) : m_buttons[action];
		pressed[action] = Read(pad, button);
		seen[button] = 0;
	}
	for (int action = 0; action < kActions; ++action)
	{
		seen[GamesOwn(action, isOtherStyle)] = 0;
	}
	for (int action = 0; action < kActions; ++action)
	{
		float& value = seen[GamesOwn(action, isOtherStyle)];
		value = std::max(value, pressed[action]);
	}

	PadValues result;
	for (int i = 0; i < kLeftTrigger; ++i)
	{
		result.buttons |= u16((seen[i] > kIsPressed) << i);
	}
	result.triggers[0] = seen[kLeftTrigger];
	result.triggers[1] = seen[kRightTrigger];
	for (int i = 0; i < 4; ++i)
	{
		result.sticks[i] = seen[kSticks + 2 * i + 1] - seen[kSticks + 2 * i];
	}
	return result;
}
