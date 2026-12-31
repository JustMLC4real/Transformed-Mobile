// Checks which buttons of a pad the game gets when the player has chosen others (host/windows/pad_buttons.h);
// for pad_test.py.
#include "../../host/windows/pad_buttons.h"
#include <cstdio>

namespace
{
	const int kNone = PadButtons::kAsTheGame;
	const u16 kUp = 1, kLeftShoulder = 0x100, kRightShoulder = 0x200, kA = 0x1000, kB = 0x2000, kX = 0x4000;
	int g_wrong;

	void Check(const char* what, bool isRight)
	{
		printf("%s: %s\n", what, isRight ? "right" : "WRONG");
		g_wrong += !isRight;
	}

	PadButtons With(int action, int button, int otherAction = PadButtons::kPause, int otherButton = kNone)
	{
		int buttons[PadButtons::kActions];
		for (int& each : buttons)
		{
			each = kNone;
		}
		buttons[action] = button;
		buttons[otherAction] = otherButton;
		PadButtons choice;
		choice.Choose(buttons);
		return choice;
	}

	PadValues Pressed(u16 buttons, float leftTrigger = 0, float rightTrigger = 0, float leftX = 0)
	{
		PadValues values;
		values.buttons = buttons;
		values.triggers[0] = leftTrigger;
		values.triggers[1] = rightTrigger;
		values.sticks[0] = leftX;
		return values;
	}
} // namespace

int main()
{
	PadValues got = PadButtons().Apply(Pressed(kA | kB, 0.3f, 0.6f, -0.4f), false);
	Check("nothing chosen: all as it is",
		got.buttons == (kA | kB) && got.triggers[0] == 0.3f && got.triggers[1] == 0.6f && got.sticks[0] == -0.4f);

	const PadButtons swapped = With(PadButtons::kAccelerate, 12, PadButtons::kItem, 17);
	got = swapped.Apply(Pressed(kA), false);
	Check("A accelerates, and fires nothing", got.buttons == 0 && got.triggers[1] == 1);
	got = swapped.Apply(Pressed(kX, 0.25f, 1), false);
	Check("the trigger fires, the rest stays", got.buttons == (kA | kX) && got.triggers[0] == 0.25f && got.triggers[1] == 0);

	const PadButtons stunts = With(PadButtons::kStuntUp, 0, PadButtons::kStuntLeft, 8);
	got = stunts.Apply(Pressed(kUp | kLeftShoulder), false);
	Check("buttons do stunts", got.buttons == 0 && got.sticks[3] == 1 && got.sticks[2] == -1);

	got = With(PadButtons::kSteerLeft, 16, PadButtons::kBrake, 18).Apply(Pressed(0, 0.5f, 0, 0.8f), false);
	Check("a trigger steers as far as it is pressed", got.triggers[0] == 0 && got.sticks[0] == 0.8f - 0.5f);

	got = With(PadButtons::kAccelerate, 13).Apply(Pressed(kB | kA), true);
	Check("the game's other layout", got.buttons == (kRightShoulder | kA));
	return g_wrong ? 1 : 0;
}
