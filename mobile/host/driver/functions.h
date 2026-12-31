// Getting at the driver's functions, for what stands between the phone's Vulkan driver and either renderer
// (host/justvk, android/dxvk).
#pragma once
#include <vulkan/vulkan.h>

namespace driver
{
	struct Driver
	{
		VkDevice device;
		PFN_vkGetDeviceProcAddr get;

		template <class Function>
		void Load(Function& function, const char* name) const
		{
			function = reinterpret_cast<Function>(get(device, name));
		}
	};

	// One of our own, as Vulkan hands functions over.
	template <class Function>
	PFN_vkVoidFunction AsProc(Function* function)
	{
		return reinterpret_cast<PFN_vkVoidFunction>(function);
	}

	// A line for the log. Each renderer has its own.
	void Tell(const char* line);
} // namespace driver
