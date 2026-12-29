// Puts the frames on the screen without the driver's part in it, for a driver that draws well but gets nothing right
// into Android's window (Missing::ownWindow). The driver draws to pictures of our own; the processor copies them to the
// window. That costs a few milliseconds of one thread for each frame, and no time of the drawing thread.
#pragma once
#include "vk_functions.h"
#include <android/native_window.h>

namespace dxvk::vkcompat
{
	// The window to make DXVK's surface on. That takes the window for itself, so here it is one that nobody sees, of
	// the same size and kind; the frames go to the real one.
	ANativeWindow* WindowForSurface(ANativeWindow* real);

	// The functions that stand in for those of the driver's window, when g_missing says so; else what is given.
	PFN_vkVoidFunction OwnWindowProc(const Driver& driver, const char* name, PFN_vkVoidFunction given);
} // namespace dxvk::vkcompat
