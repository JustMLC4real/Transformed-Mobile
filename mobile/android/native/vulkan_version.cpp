// What android/java/nl/sasrt/common/VideoDriver.java asks: the Vulkan version of the device's own driver.
#include <dlfcn.h>
#include <jni.h>
#include <vector>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

namespace
{
	// 0 when there is no driver, or when it does not answer.
	uint32_t DriverVersion()
	{
		void* const library = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
		if (!library)
		{
			return 0;
		}
		const auto find = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr"));
		const auto create = reinterpret_cast<PFN_vkCreateInstance>(find(nullptr, "vkCreateInstance"));
		// (as DXVK asks it: some drivers show no video chip to who names no version)
		VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
		application.apiVersion = VK_API_VERSION_1_3;
		VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
		info.pApplicationInfo = &application;
		VkInstance instance;
		if (create(&info, nullptr, &instance) != VK_SUCCESS)
		{
			return 0;
		}
		const auto list =
			reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(find(instance, "vkEnumeratePhysicalDevices"));
		const auto ask =
			reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(find(instance, "vkGetPhysicalDeviceProperties"));
		const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(find(instance, "vkDestroyInstance"));
		uint32_t count = 0;
		list(instance, &count, nullptr);
		std::vector<VkPhysicalDevice> chips(count);
		list(instance, &count, chips.data());
		uint32_t version = 0;
		for (const VkPhysicalDevice chip : chips)
		{
			VkPhysicalDeviceProperties properties;
			ask(chip, &properties);
			version = properties.apiVersion > version ? properties.apiVersion : version;
		}
		destroy(instance, nullptr);
		return version;
	}
} // namespace

extern "C" JNIEXPORT jint JNICALL Java_nl_sasrt_common_VideoDriver_askVersion(JNIEnv*, jclass)
{
	return jint(DriverVersion());
}
