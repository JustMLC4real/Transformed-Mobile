// Which of the port's shortcuts in drawing are left out (SlSceneShortcuts.h).
//
// Environment variable, for testing: SART_ORIGINAL=<sum of SlSceneShortcut values, or "all"> leaves those out from the
// start.
#include "SlSceneShortcuts.h"
#include <stdlib.h>
#include <string.h>

namespace
{
	unsigned int FromText(const char* text)
	{
		if (text == 0)
		{
			return 0;
		}
		return strcmp(text, "all") == 0 ? SlSceneShortcut::kAll : static_cast<unsigned int>(strtoul(text, 0, 0));
	}

	// Written by the game's thread and read by the render thread. A frame that is being drawn at the change may get
	// some of it one way and some the other; a test waits a few frames before it looks.
	volatile unsigned int g_leftOut = FromText(getenv("SART_ORIGINAL"));
} // namespace

bool SlSceneShortcut::IsTaken(Which which)
{
	return (g_leftOut & which) == 0;
}

void SlSceneShortcut::LeaveOut(unsigned int which)
{
	g_leftOut = which;
}

unsigned int SlSceneShortcut::LeftOut()
{
	return g_leftOut;
}
