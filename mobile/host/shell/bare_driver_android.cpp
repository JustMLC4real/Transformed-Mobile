// A graphics driver out of a file, in the place of the device's own (dev/android/fake_adreno.py). Android's Vulkan library
// can't be given one from a shell, so this calls the driver itself. What that library adds, a surface on a window, is
// stood in for here: with SASRT_OWNWINDOW=1 nothing else of it is used (driver/own_window.cpp).
//
//   SASRT_VULKAN=<file>    the driver, as Android's packages have it
//   SASRT_CHIP=<files>     what stands in for its chip (dev/android/fake_adreno.cpp) and the other libraries that it needs,
//   with a
//                          : between them, each after what it needs itself. The driver's calls go there first.
#include "guest.h"
#include "run.h"
#include <algorithm>
#include <dlfcn.h>
#include <iterator>
#include <sstream>
#include <stdlib.h>
#include <string>
#include <vector>
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>

namespace
{
	// ---- Android's own structures for a driver (hardware.h and hwvulkan.h)

	struct Module;

	struct Device
	{
		uint32_t tag, version;
		Module* module;
		uint64_t reserved[12];
		int (*close)(Device*);
		PFN_vkEnumerateInstanceExtensionProperties enumerateExtensions;
		PFN_vkCreateInstance createInstance;
		PFN_vkGetInstanceProcAddr getProc;
	};

	struct Module
	{
		uint32_t tag;
		uint16_t version, interfaceVersion;
		const char *id, *name, *author;

		struct
		{
			int (*open)(const Module*, const char* id, Device**);
		}* methods;
	};

	Device* s_driver;

	// ---- the names that the driver doesn't know

	const VkExtensionProperties kOfInstance[] = {
		{VK_KHR_SURFACE_EXTENSION_NAME, 25}, {VK_KHR_ANDROID_SURFACE_EXTENSION_NAME, 6}};
	const VkExtensionProperties kOfDevice[] = {{VK_KHR_SWAPCHAIN_EXTENSION_NAME, 70}};

	template <class List>
	VkResult AddTo(
		std::vector<VkExtensionProperties> all, const List& added, uint32_t* count, VkExtensionProperties* out)
	{
		all.insert(all.end(), std::begin(added), std::end(added));
		if (out)
		{
			*count = std::min(*count, uint32_t(all.size()));
			std::copy_n(all.begin(), *count, out);
		}
		else
		{
			*count = uint32_t(all.size());
		}
		return VK_SUCCESS;
	}

	template <class List>
	std::vector<const char*> Without(const List& added, const char* const* names, uint32_t count)
	{
		std::vector<const char*> left;
		std::copy_if(names, names + count, std::back_inserter(left),
			[&](const char* name)
			{
				return std::none_of(std::begin(added), std::end(added),
					[&](const VkExtensionProperties& one) { return !strcmp(name, one.extensionName); });
			});
		return left;
	}

	VkInstance s_instance;

	template <class Function>
	Function Get(const char* name)
	{
		return reinterpret_cast<Function>(s_driver->getProc(s_instance, name));
	}

	VkResult VKAPI_CALL EnumerateInstanceExtensions(const char*, uint32_t* count, VkExtensionProperties* out)
	{
		uint32_t own = 0;
		s_driver->enumerateExtensions(nullptr, &own, nullptr);
		std::vector<VkExtensionProperties> all(own);
		s_driver->enumerateExtensions(nullptr, &own, all.data());
		return AddTo(all, kOfInstance, count, out);
	}

	VkResult VKAPI_CALL CreateInstance(
		const VkInstanceCreateInfo* info, const VkAllocationCallbacks* callbacks, VkInstance* instance)
	{
		VkInstanceCreateInfo own = *info;
		const auto names = Without(kOfInstance, info->ppEnabledExtensionNames, info->enabledExtensionCount);
		own.ppEnabledExtensionNames = names.data();
		own.enabledExtensionCount = uint32_t(names.size());
		const VkResult result = s_driver->createInstance(&own, callbacks, instance);
		s_instance = *instance;
		return result;
	}

	VkResult VKAPI_CALL EnumerateDeviceExtensions(
		VkPhysicalDevice chip, const char*, uint32_t* count, VkExtensionProperties* out)
	{
		const auto enumerate = Get<PFN_vkEnumerateDeviceExtensionProperties>("vkEnumerateDeviceExtensionProperties");
		uint32_t own = 0;
		enumerate(chip, nullptr, &own, nullptr);
		std::vector<VkExtensionProperties> all(own);
		enumerate(chip, nullptr, &own, all.data());
		return AddTo(all, kOfDevice, count, out);
	}

	VkResult VKAPI_CALL CreateDevice(
		VkPhysicalDevice chip, const VkDeviceCreateInfo* info, const VkAllocationCallbacks* callbacks, VkDevice* device)
	{
		VkDeviceCreateInfo own = *info;
		const auto names = Without(kOfDevice, info->ppEnabledExtensionNames, info->enabledExtensionCount);
		own.ppEnabledExtensionNames = names.data();
		own.enabledExtensionCount = uint32_t(names.size());
		return Get<PFN_vkCreateDevice>("vkCreateDevice")(chip, &own, callbacks, device);
	}

	// ---- the surface

	VkResult VKAPI_CALL CreateSurface(
		VkInstance, const VkAndroidSurfaceCreateInfoKHR* info, const VkAllocationCallbacks*, VkSurfaceKHR* surface)
	{
		*surface = reinterpret_cast<VkSurfaceKHR>(info->window);
		return VK_SUCCESS;
	}

	void VKAPI_CALL DestroySurface(VkInstance, VkSurfaceKHR, const VkAllocationCallbacks*) {}

	VkResult VKAPI_CALL GetSurfaceSupport(VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32* isSupported)
	{
		*isSupported = VK_TRUE;
		return VK_SUCCESS;
	}

	VkResult VKAPI_CALL GetSurfaceCapabilities(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR* out)
	{
		const VkExtent2D size = {uint32_t(g_windowWidth), uint32_t(g_windowHeight)};
		*out = {};
		out->minImageCount = 3;
		out->maxImageCount = 8;
		out->currentExtent = out->minImageExtent = out->maxImageExtent = size;
		out->maxImageArrayLayers = 1;
		out->supportedTransforms = out->currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
		out->supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
		out->supportedUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		return VK_SUCCESS;
	}

	template <class Value>
	VkResult GiveOne(const Value& value, uint32_t* count, Value* out)
	{
		if (out && *count)
		{
			*out = value;
		}
		*count = 1;
		return VK_SUCCESS;
	}

	VkResult VKAPI_CALL GetSurfaceFormats(VkPhysicalDevice, VkSurfaceKHR, uint32_t* count, VkSurfaceFormatKHR* out)
	{
		return GiveOne({VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}, count, out);
	}

	VkResult VKAPI_CALL GetPresentModes(VkPhysicalDevice, VkSurfaceKHR, uint32_t* count, VkPresentModeKHR* out)
	{
		return GiveOne(VK_PRESENT_MODE_FIFO_KHR, count, out);
	}

	PFN_vkVoidFunction VKAPI_CALL GetProc(VkInstance instance, const char* name)
	{
		const std::pair<const char*, void*> own[] = {
			{"vkGetInstanceProcAddr", (void*)&GetProc},
			{"vkEnumerateInstanceExtensionProperties", (void*)&EnumerateInstanceExtensions},
			{"vkCreateInstance", (void*)&CreateInstance},
			{"vkEnumerateDeviceExtensionProperties", (void*)&EnumerateDeviceExtensions},
			{"vkCreateDevice", (void*)&CreateDevice},
			{"vkCreateAndroidSurfaceKHR", (void*)&CreateSurface},
			{"vkDestroySurfaceKHR", (void*)&DestroySurface},
			{"vkGetPhysicalDeviceSurfaceSupportKHR", (void*)&GetSurfaceSupport},
			{"vkGetPhysicalDeviceSurfaceCapabilitiesKHR", (void*)&GetSurfaceCapabilities},
			{"vkGetPhysicalDeviceSurfaceFormatsKHR", (void*)&GetSurfaceFormats},
			{"vkGetPhysicalDeviceSurfacePresentModesKHR", (void*)&GetPresentModes},
		};
		for (const auto& [ownName, function] : own)
		{
			if (!strcmp(name, ownName))
			{
				return reinterpret_cast<PFN_vkVoidFunction>(function);
			}
		}
		return s_driver->getProc(instance, name);
	}
} // namespace

void* HostVulkan()
{
	const char* const path = getenv("SASRT_VULKAN");
	if (!path)
	{
		return nullptr;
	}
	const char* const before = getenv("SASRT_CHIP");
	std::istringstream files(before ? before : "");
	for (std::string file; std::getline(files, file, ':');)
	{
		if (!dlopen(file.c_str(), RTLD_NOW | RTLD_GLOBAL))
		{
			Log("%s can't be opened: %s", file.c_str(), dlerror());
		}
	}
	void* const library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	const auto* const module = library ? static_cast<const Module*>(dlsym(library, "HMI")) : nullptr;
	if (!module || module->methods->open(module, "vk0", &s_driver) != 0)
	{
		Log("the driver %s can't be opened: %s", path, library ? "it has no way in" : dlerror());
		return nullptr;
	}
	return reinterpret_cast<void*>(&GetProc);
}
