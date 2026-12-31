#include "window.h"
#import <QuartzCore/CAMetalLayer.h>
#include <vulkan/vulkan_metal.h>

namespace justvk
{
	// iOS has no Vulkan: MoltenVK makes Metal of it.
	const char* const kVulkanLibrary = "@rpath/MoltenVK.framework/MoltenVK";
	const char* const kSurfaceExtension = "VK_EXT_metal_surface";
	const bool kIsBlueFirst = true; // (with red first, as on Android, iOS ends the app)

	namespace
	{
		CAMetalLayer* LayerOf(ANativeWindow* window)
		{
			return (__bridge CAMetalLayer*)reinterpret_cast<void*>(window);
		}
	} // namespace

	WindowSize SizeOf(ANativeWindow* window)
	{
		const CGSize size = LayerOf(window).drawableSize;
		return {u32(size.width), u32(size.height)};
	}

	bool MakeSurface(ANativeWindow* window, VkSurfaceKHR& surface)
	{
		const auto create = reinterpret_cast<PFN_vkCreateMetalSurfaceEXT>(
			vk.GetInstanceProcAddr(g_chip.instance, "vkCreateMetalSurfaceEXT"));
		VkMetalSurfaceCreateInfoEXT info = {VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT};
		info.pLayer = LayerOf(window);
		return create && Check(create(g_chip.instance, &info, nullptr, &surface), "vkCreateMetalSurfaceEXT");
	}
} // namespace justvk
