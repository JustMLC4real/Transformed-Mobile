#include "window.h"
#include "ways.h"
#include "driver/own_window.h"
#include <android/native_window.h>
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan_android.h>

namespace justvk
{
	const char* const kVulkanLibrary = "libvulkan.so";
	const char* const kSurfaceExtension = "VK_KHR_android_surface";
	const bool kIsBlueFirst = false;

	WindowSize SizeOf(ANativeWindow* window)
	{
		return {u32(ANativeWindow_getWidth(window)), u32(ANativeWindow_getHeight(window))};
	}

	bool MakeSurface(ANativeWindow* window, VkSurfaceKHR& surface)
	{
		const auto create = reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(
			vk.GetInstanceProcAddr(g_chip.instance, "vkCreateAndroidSurfaceKHR"));
		VkAndroidSurfaceCreateInfoKHR info = {VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
		info.window = g_ways.ownWindow ? driver::UnseenWindow(window) : window;
		return create && Check(create(g_chip.instance, &info, nullptr, &surface), "vkCreateAndroidSurfaceKHR");
	}
} // namespace justvk
