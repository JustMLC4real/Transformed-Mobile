// Not in the original: the ways in which the port draws a frame with less work than the PC version does, and a switch
// that leaves each of them out again. With all of them left out a frame is drawn as the PC version draws it. That is
// how the two are compared: every shortcut has to give the same picture (guest/src/test/ParityTest.cpp, dev/android/parity.py).
#pragma once

namespace SlSceneShortcut
{
	enum Which : unsigned int
	{
		kLightInOnePass = 1u << 0,      // guest/src/scene/SlSceneOnePass.cpp
		kSceneCopiedWhenRead = 1u << 1, // guest/src/scene/SlSceneLazyCopy.cpp
		kFourTexelsARead = 1u << 2,     // SlScenePSSMMaskTask.cpp: FOUR
		kTargetsCleared = 1u << 3,      // a target cleared where all of it is about to be drawn over
		kPassesJoined = 1u << 4,        // a depth target given to a pass that doesn't use it, so that it joins the next
		// Only on a graphics chip that hangs on them: no marks in the stencil for the pixels within a lamp's reach, and
		// no depth of the water (guest/src/scene/SlSceneUnseenSteps.cpp)
		kUnseenStepsSkipped = 1u << 5,
		kAll = (1u << 6) - 1,

		// The original's own, for a test: a track's list of what is to be seen from each part of it (SlAlwaysDrawn.h).
		// Without it all is drawn, or half of what it hides: with n << kHalfShift the things with bit n - 1 in their number.
		kVisibilityList = 1u << 6,
		// The things that the list hides wrongly drawn all the same (SlAlwaysDrawn.h): left out, the game's own picture.
		kListMended = 1u << 7,
		kHalfShift = 8
	};

	// False: a test has asked for the original's way.
	bool IsTaken(Which which);

	// For the tests: these are left out of the frames drawn from now on (a sum of Which).
	void LeaveOut(unsigned int which);

	// What is left out now.
	unsigned int LeftOut();
} // namespace SlSceneShortcut
