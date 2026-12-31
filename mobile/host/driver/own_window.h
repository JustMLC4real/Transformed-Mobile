// Puts the frames on the screen without the driver's part in it, for a driver that draws well but gets nothing right
// into Android's window. The driver draws to pictures of our own; the processor copies them to the window. That costs a
// few milliseconds of one thread for each frame, and no time of the drawing thread.
#pragma once
#include "functions.h"
#include <android/native_window.h>

namespace driver
{
	// The window to make the renderer's surface on. That takes the window for itself, so here it is one that nobody
	// sees, of the same size and kind; the frames go to the real one.
	ANativeWindow* UnseenWindow(ANativeWindow* real);

	struct OwnWindowNeeds
	{
		uint32_t family;      // of the queue that draws
		uint32_t hostTypes;   // a bit for each kind of memory that the processor can write to
		uint32_t cachedTypes; // those of them that it reads fast
	};

	// The functions that stand in for those of the driver's window; for others what is given.
	PFN_vkVoidFunction OwnWindowProc(
		const Driver& driver, const OwnWindowNeeds& needs, const char* name, PFN_vkVoidFunction given);
} // namespace driver
