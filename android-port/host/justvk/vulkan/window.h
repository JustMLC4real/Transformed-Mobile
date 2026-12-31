// The app's window, as each system has it: Android's own (window_android.cpp), or a layer of Metal on iOS (window_ios.mm).
#pragma once
#include "driver.h"

struct ANativeWindow; // (on iOS a CAMetalLayer is behind it)

namespace justvk
{
	extern const char* const kVulkanLibrary;    // where Vulkan is, when the host gives no driver of its own
	extern const char* const kSurfaceExtension; // that Vulkan needs to draw on such a window
	extern const bool kIsBlueFirst;             // in its pictures: else a pixel begins with its red

	struct WindowSize
	{
		u32 width, height;
	};

	WindowSize SizeOf(ANativeWindow* window);

	// False: it can't be drawn on.
	bool MakeSurface(ANativeWindow* window, VkSurfaceKHR& surface);
} // namespace justvk
