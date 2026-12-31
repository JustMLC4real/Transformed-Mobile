// Not in the original: what the port draws although the track's own list says that it can't be seen.
//
// A track comes with a list, made beforehand by its makers, of what is to be seen from each part of it; the game draws
// nothing else. On some tracks the list is wrong: Ocean View's rainbow is not on it at the start line, so it jumps into
// sight a little further on. What is named here (guest/src/scene/SlAlwaysDrawn.cpp) is drawn from everywhere.
#pragma once

namespace SlAlwaysDrawn
{
	// A part of a model that the list hides: the hash of the model's name, the place of its command in the model's
	// commands, and which of the command's instances (0 when it has none).
	bool IsPart(unsigned int model, unsigned int command, unsigned int instance);

	// An animated object or a light that the list hides: its number in the list.
	bool IsObject(unsigned int number);

	// For the test that finds them (dev/android/missing.py): how many different things have been asked for since the start.
	unsigned int AskedFor();
} // namespace SlAlwaysDrawn
