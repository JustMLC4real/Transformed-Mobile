// The player's own choice of buttons on a pad: for each thing that a pad does in a race, which of its buttons does it.
#pragma once
#include "guest.h"

// A pad as XInput has it: 16 buttons in bits, two triggers (0 to 1), and two sticks (-1 to 1, up and right are more).
struct PadValues
{
	u16 buttons = 0;
	float triggers[2] = {};
	float sticks[4] = {}; // left x and y, right x and y
};

class PadButtons
{
public:
	// The order of the app (PadButtons.java).
	enum Action
	{
		kAccelerate,
		kBrake, // and drift
		kItem,
		kLookBack,
		kStuntUp,
		kStuntDown,
		kStuntLeft,
		kStuntRight,
		kSteerLeft,
		kSteerRight,
		kUp, // to aim an item, and in the air
		kDown,
		kPause,
		kActions
	};

	// A button of the pad: 0 to 15 XInput's bits, 16 and 17 the triggers, from 18 on the ways of the sticks, for each axis
	// first down or left and then up or right. kAsTheGame: whichever the game has for it.
	static const int kAsTheGame = -1;

	void Choose(const int* buttons); // one for each action

	// What the game is to see while its player drives. isOtherStyle: the second of the two layouts in the game's own options.
	PadValues Apply(const PadValues& pad, bool isOtherStyle) const;

private:
	int m_buttons[kActions];
	bool m_isUsed = false;
};
