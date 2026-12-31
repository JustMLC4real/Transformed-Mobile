#include "driver.h"
#include "driver/faults.h"
#include "phone.h"
#include "ways.h"
#include "window.h"
#ifdef __ANDROID__
#include "driver/own_window.h"
#endif
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <set>
#include <vector>

namespace justvk
{
	Functions vk;
	Chip g_chip;

	namespace
	{
		// Each has a name of its own.
		const char* const kVersion = "version 1, Oliebol";

		std::string s_driverName;

		template <class Function>
		void Load(Function& function, PFN_vkVoidFunction address)
		{
			function = reinterpret_cast<Function>(address);
		}

		bool OpenInstance()
		{
			PFN_vkCreateInstance create;
			Load(create, vk.GetInstanceProcAddr(nullptr, "vkCreateInstance"));
			// (Its version isn't asked for: Qualcomm's 615 to 819 open and close themselves for that, and then free
			// something twice. One with less than 1.1 refuses this, and ChooseChip looks at what the chip has.)
			const char* const extensions[] = {"VK_KHR_surface", kSurfaceExtension};
			VkApplicationInfo application = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
			application.pApplicationName = "Transformed Mobile";
			application.apiVersion = VK_API_VERSION_1_1;
			VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
			info.pApplicationInfo = &application;
			info.enabledExtensionCount = 2;
			info.ppEnabledExtensionNames = extensions;
			const char* const checker = "VK_LAYER_KHRONOS_validation";
			if (getenv("SASRT_VALIDATE"))
			{
				info.enabledLayerCount = 1;
				info.ppEnabledLayerNames = &checker;
			}
			if (!Check(create(&info, nullptr, &g_chip.instance), "vkCreateInstance"))
			{
				return false;
			}
#define LOAD(name) Load(vk.name, vk.GetInstanceProcAddr(g_chip.instance, "vk" #name));
			VULKAN_INSTANCE_FUNCTIONS(LOAD)
#undef LOAD
			return true;
		}

		// The first family that can draw. (On a phone there is one, and it can show pictures too.)
		bool FindQueue(VkPhysicalDevice chip, u32& family)
		{
			u32 count = 0;
			vk.GetPhysicalDeviceQueueFamilyProperties(chip, &count, nullptr);
			std::vector<VkQueueFamilyProperties> families(count);
			vk.GetPhysicalDeviceQueueFamilyProperties(chip, &count, families.data());
			for (family = 0; family < count; ++family)
			{
				if (families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)
				{
					return true;
				}
			}
			return false;
		}

		// Older drivers don't tell which one they are.
		VkDriverId DriverOf(u32 maker)
		{
			switch (maker)
			{
			case 0x5143:
				return VK_DRIVER_ID_QUALCOMM_PROPRIETARY;
			case 0x13B5:
				return VK_DRIVER_ID_ARM_PROPRIETARY;
			case 0x1010:
				return VK_DRIVER_ID_IMAGINATION_PROPRIETARY;
			default:
				return VkDriverId(0);
			}
		}

		// Prefers a real chip over one that the processor plays.
		bool ChooseChip()
		{
			u32 count = 0;
			vk.EnumeratePhysicalDevices(g_chip.instance, &count, nullptr);
			std::vector<VkPhysicalDevice> chips(count);
			vk.EnumeratePhysicalDevices(g_chip.instance, &count, chips.data());
			for (const VkPhysicalDevice chip : chips)
			{
				VkPhysicalDeviceDriverProperties driver = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
				VkPhysicalDeviceProperties2 properties = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
				vk.GetPhysicalDeviceProperties2(chip, &properties);
				u32 family;
				if (properties.properties.apiVersion < VK_API_VERSION_1_1 || !FindQueue(chip, family))
				{
					Log("%s: Vulkan %u.%u will not do", properties.properties.deviceName,
						VK_API_VERSION_MAJOR(properties.properties.apiVersion),
						VK_API_VERSION_MINOR(properties.properties.apiVersion));
					continue;
				}
				const bool isPlayed = properties.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
				if (!g_chip.physical || !isPlayed)
				{
					g_chip.physical = chip;
					g_chip.properties = properties.properties;
					g_chip.driver = driver.driverID ? driver.driverID : DriverOf(properties.properties.vendorID);
					s_driverName = driver.driverName;
					g_chip.family = family;
				}
				if (!isPlayed)
				{
					break;
				}
			}
			return g_chip.physical;
		}

		std::set<std::string> ExtensionsOfChip()
		{
			u32 count = 0;
			vk.EnumerateDeviceExtensionProperties(g_chip.physical, nullptr, &count, nullptr);
			std::vector<VkExtensionProperties> found(count);
			vk.EnumerateDeviceExtensionProperties(g_chip.physical, nullptr, &count, found.data());
			std::set<std::string> names;
			for (const VkExtensionProperties& extension : found)
			{
				names.insert(extension.extensionName);
			}
			return names;
		}

		// Whether only what Vulkan 1.1 asks of every chip is used of it. (SASRT_FEWFEATURES: for testing)
		bool HasOnlyTheLeast()
		{
			static const bool s_hasLeast = getenv("SASRT_FEWFEATURES");
			return s_hasLeast || g_ways.careful;
		}

		// For testing: SASRT_FAULT=justvk, that JustVK paints nothing whatever way it takes, so that DXVK takes over.
		void VKAPI_CALL DrawNothing(VkCommandBuffer, u32, u32, u32, u32) {}

		bool IsHopeless()
		{
			const char* const fault = getenv("SASRT_FAULT");
			return fault && !strcmp(fault, "justvk");
		}

		// The driver's own function, or what stands in for it.
		PFN_vkVoidFunction FindFunction(const char* name)
		{
			static const driver::Driver s_driver = {g_chip.device, vk.GetDeviceProcAddr};
			if (IsHopeless() && !strcmp(name, "vkCmdDraw"))
			{
				return driver::AsProc(DrawNothing);
			}
			const PFN_vkVoidFunction function =
				driver::FaultyProc(s_driver, name, vk.GetDeviceProcAddr(g_chip.device, name), true);
#ifdef __ANDROID__
			if (!g_ways.ownWindow)
			{
				return function;
			}
			driver::OwnWindowNeeds needs = {g_chip.family, 0, 0};
			for (u32 i = 0; i < g_chip.memory.memoryTypeCount; ++i)
			{
				const VkMemoryPropertyFlags has = g_chip.memory.memoryTypes[i].propertyFlags;
				needs.hostTypes |= u32((has & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0) << i;
				needs.cachedTypes |= u32((has & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) != 0) << i;
			}
			return driver::OwnWindowProc(s_driver, needs, name, function);
#else
			return function;
#endif
		}

		// Of what the chip can do, that which is used here.
		VkPhysicalDeviceFeatures UsefulFeatures(const VkPhysicalDeviceFeatures& all)
		{
			VkPhysicalDeviceFeatures features = {};
			if (HasOnlyTheLeast())
			{
				features.textureCompressionBC = all.textureCompressionBC; // (the pictures have to be stored somehow)
				features.textureCompressionASTC_LDR = all.textureCompressionASTC_LDR;
				return features;
			}
			features.dualSrcBlend = all.dualSrcBlend;
			features.independentBlend = all.independentBlend;
			features.occlusionQueryPrecise = all.occlusionQueryPrecise;
			features.samplerAnisotropy = all.samplerAnisotropy;
			features.textureCompressionBC = all.textureCompressionBC;
			features.textureCompressionASTC_LDR = all.textureCompressionASTC_LDR;
			features.fillModeNonSolid = all.fillModeNonSolid;
			features.robustBufferAccess = getenv("SASRT_ROBUST") ? all.robustBufferAccess : VK_FALSE;
			return features;
		}
	} // namespace

	void Log(const char* format, ...)
	{
		char text[1024];
		va_list arguments;
		va_start(arguments, format);
		vsnprintf(text, sizeof(text), format, arguments);
		va_end(arguments);
		fprintf(stderr, "JustVK: %s\n", text);
	}

	bool Check(VkResult result, const char* what)
	{
		if (result >= 0)
		{
			return true;
		}
		static int told;
		if (told++ < 50)
		{
			Log("%s: %d", what, int(result));
		}
		if (result == VK_ERROR_DEVICE_LOST)
		{
			KeepHang();
		}
		return false;
	}

	const char* const kRendererName = "JustVK";

	ChipFacts FactsOfChip()
	{
		const VkPhysicalDeviceProperties& chip = g_chip.properties;
		return {chip.deviceName, chip.vendorID, chip.deviceID, chip.limits.maxImageDimension2D,
			chip.limits.maxImageDimension3D, chip.limits.pointSizeRange[1]};
	}

	bool OpenDriver(void* getProc)
	{
		vk.GetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(getProc);
		if (!getProc)
		{
			void* const library = dlopen(kVulkanLibrary, RTLD_NOW);
			vk.GetInstanceProcAddr =
				library ? (PFN_vkGetInstanceProcAddr)dlsym(library, "vkGetInstanceProcAddr") : nullptr;
		}
		if (!vk.GetInstanceProcAddr || !OpenInstance() || !ChooseChip())
		{
			Log("Missing: a graphics chip with Vulkan 1.1");
			return false;
		}
		vk.GetPhysicalDeviceMemoryProperties(g_chip.physical, &g_chip.memory);
		VkPhysicalDeviceFeatures2 features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
		vk.GetPhysicalDeviceFeatures2(g_chip.physical, &features);
		ImitatePhone();
		KeepPhones(features.features);
		const VkPhysicalDeviceProperties& chip = g_chip.properties;
		// (the app reads this line: RunLogs.java)
		Log("Found device: %s (%s %u.%u.%u)", chip.deviceName, s_driverName.c_str(),
			VK_API_VERSION_MAJOR(chip.driverVersion), VK_API_VERSION_MINOR(chip.driverVersion),
			VK_API_VERSION_PATCH(chip.driverVersion));
		Log("%s, by Vulkan %u.%u.%u", kVersion, VK_API_VERSION_MAJOR(chip.apiVersion),
			VK_API_VERSION_MINOR(chip.apiVersion), VK_API_VERSION_PATCH(chip.apiVersion));
		ChooseWays();
		g_chip.features = UsefulFeatures(features.features);
		StartBlendsTwo();
		return true;
	}

	bool OpenDevice()
	{
		if (g_chip.device)
		{
			return true;
		}
		std::set<std::string> has = ExtensionsOfChip();
		std::vector<const char*> extensions = {"VK_KHR_swapchain"};
		// (who doesn't do all of Vulkan says so with this one, and wants it to be asked for: MoltenVK)
		if (has.count("VK_KHR_portability_subset"))
		{
			extensions.push_back("VK_KHR_portability_subset");
		}
		if (HasOnlyTheLeast())
		{
			has.clear();
		}
		KeepPhones(has);
		VkPhysicalDeviceFeatures2 features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};

		// (each of these is asked for what it has, and given back like that)
		VkPhysicalDeviceShaderDemoteToHelperInvocationFeaturesEXT demote = {
			VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES_EXT};
		VkPhysicalDevice4444FormatsFeaturesEXT fourBits = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_4444_FORMATS_FEATURES_EXT};
		const auto want = [&](const char* name, auto* its)
		{
			if (has.count(name))
			{
				extensions.push_back(name);
				its->pNext = features.pNext;
				features.pNext = its;
			}
		};
		want("VK_EXT_shader_demote_to_helper_invocation", &demote);
		want("VK_EXT_4444_formats", &fourBits);
		g_chip.hasFormatLists = has.count("VK_KHR_image_format_list");
		if (g_chip.hasFormatLists)
		{
			extensions.push_back("VK_KHR_image_format_list");
		}
		for (const char* const name :
			{"VK_KHR_load_store_op_none", "VK_EXT_load_store_op_none", "VK_QCOM_render_pass_store_ops"})
		{
			if (has.count(name) && !g_chip.canStoreNothing)
			{
				extensions.push_back(name);
				g_chip.canStoreNothing = true;
			}
		}
		vk.GetPhysicalDeviceFeatures2(g_chip.physical, &features);
		features.features = g_chip.features;
		demote.shaderDemoteToHelperInvocation &= HasPhone("shaderDemoteToHelperInvocation");
		fourBits.formatA4R4G4B4 &= HasPhone("formatA4R4G4B4");
		g_chip.canDemote = demote.shaderDemoteToHelperInvocation && !getenv("SASRT_NODEMOTE");
		g_chip.hasFourBits = fourBits.formatA4R4G4B4;

		const float priority = 1;
		VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
		queue.queueFamilyIndex = g_chip.family;
		queue.queueCount = 1;
		queue.pQueuePriorities = &priority;
		VkDeviceCreateInfo info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &features};
		info.queueCreateInfoCount = 1;
		info.pQueueCreateInfos = &queue;
		info.enabledExtensionCount = u32(extensions.size());
		info.ppEnabledExtensionNames = extensions.data();
		if (!Check(vk.CreateDevice(g_chip.physical, &info, nullptr, &g_chip.device), "vkCreateDevice") ||
			!g_chip.device)
		{
			return false;
		}
#define LOAD(name) Load(vk.name, FindFunction("vk" #name));
		VULKAN_DEVICE_FUNCTIONS(LOAD)
#undef LOAD
		vk.GetDeviceQueue(g_chip.device, g_chip.family, 0, &g_chip.queue);
		Log("its device: demote %d, two colours %d, separate blending %d, exact counts %d, format lists %d, storing "
			"nothing %d",
			g_chip.canDemote, g_chip.features.dualSrcBlend, g_chip.features.independentBlend,
			g_chip.features.occlusionQueryPrecise, g_chip.hasFormatLists, g_chip.canStoreNothing);
		return true;
	}

	bool CanUse(VkFormat format, VkFormatFeatureFlags features)
	{
		// For testing: as if the chip didn't know the PC's packed pictures, as those of phones.
		static const bool s_isPhone = getenv("SASRT_NODXT");
		if (s_isPhone && format >= VK_FORMAT_BC1_RGB_UNORM_BLOCK && format <= VK_FORMAT_BC7_SRGB_BLOCK)
		{
			return false;
		}
		VkFormatProperties properties;
		vk.GetPhysicalDeviceFormatProperties(g_chip.physical, format, &properties);
		return (PhonesFormat(format, properties.optimalTilingFeatures) & features) == features;
	}
} // namespace justvk

void driver::Tell(const char* line)
{
	justvk::Log("%s", line);
}
