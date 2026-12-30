// The phone's Vulkan driver: its functions, the graphics chip, and what that can do. Vulkan 1.1 is enough.
#pragma once
#include <cstdint>
#include <string>
#include <vulkan/vulkan.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t i32;

namespace justvk
{
// Those of the instance, and those of the device.
#define VULKAN_INSTANCE_FUNCTIONS(X)                                                                                   \
	X(CreateDevice)                                                                                                    \
	X(DestroySurfaceKHR)                                                                                               \
	X(EnumerateDeviceExtensionProperties)                                                                              \
	X(EnumeratePhysicalDevices)                                                                                        \
	X(GetDeviceProcAddr)                                                                                               \
	X(GetPhysicalDeviceFeatures2)                                                                                      \
	X(GetPhysicalDeviceFormatProperties)                                                                               \
	X(GetPhysicalDeviceMemoryProperties)                                                                               \
	X(GetPhysicalDeviceProperties2)                                                                                    \
	X(GetPhysicalDeviceQueueFamilyProperties)                                                                          \
	X(GetPhysicalDeviceSurfaceCapabilitiesKHR)                                                                         \
	X(GetPhysicalDeviceSurfaceFormatsKHR)                                                                              \
	X(GetPhysicalDeviceSurfacePresentModesKHR)                                                                         \
	X(GetPhysicalDeviceSurfaceSupportKHR)

// Those that write a command, or that have to keep their place among them (notes.h).
#define VULKAN_COMMANDS(X)                                                                                             \
	X(BeginCommandBuffer)                                                                                              \
	X(CmdBeginQuery)                                                                                                   \
	X(CmdBeginRenderPass)                                                                                              \
	X(CmdBindDescriptorSets)                                                                                           \
	X(CmdBindIndexBuffer)                                                                                              \
	X(CmdBindPipeline)                                                                                                 \
	X(CmdBindVertexBuffers)                                                                                            \
	X(CmdBlitImage)                                                                                                    \
	X(CmdClearAttachments)                                                                                             \
	X(CmdClearColorImage)                                                                                              \
	X(CmdClearDepthStencilImage)                                                                                       \
	X(CmdCopyBufferToImage)                                                                                            \
	X(CmdCopyImage)                                                                                                    \
	X(CmdCopyImageToBuffer)                                                                                            \
	X(CmdDraw)                                                                                                         \
	X(CmdDrawIndexed)                                                                                                  \
	X(CmdEndQuery)                                                                                                     \
	X(CmdEndRenderPass)                                                                                                \
	X(CmdPipelineBarrier)                                                                                              \
	X(CmdPushConstants)                                                                                                \
	X(CmdResetQueryPool)                                                                                               \
	X(CmdSetBlendConstants)                                                                                            \
	X(CmdSetDepthBias)                                                                                                 \
	X(CmdSetScissor)                                                                                                   \
	X(CmdSetStencilCompareMask)                                                                                        \
	X(CmdSetStencilReference)                                                                                          \
	X(CmdSetStencilWriteMask)                                                                                          \
	X(CmdSetViewport)                                                                                                  \
	X(CmdWriteTimestamp)                                                                                               \
	X(UpdateDescriptorSets)

#define VULKAN_DEVICE_FUNCTIONS(X)                                                                                     \
	X(AllocateCommandBuffers)                                                                                          \
	X(AllocateDescriptorSets)                                                                                          \
	X(AllocateMemory)                                                                                                  \
	X(BindBufferMemory)                                                                                                \
	X(BindImageMemory)                                                                                                 \
	X(CreateBuffer)                                                                                                    \
	X(CreateCommandPool)                                                                                               \
	X(CreateDescriptorPool)                                                                                            \
	X(CreateDescriptorSetLayout)                                                                                       \
	X(CreateFence)                                                                                                     \
	X(CreateFramebuffer)                                                                                               \
	X(CreateGraphicsPipelines)                                                                                         \
	X(CreateImage)                                                                                                     \
	X(CreateImageView)                                                                                                 \
	X(CreatePipelineCache)                                                                                             \
	X(CreatePipelineLayout)                                                                                            \
	X(CreateQueryPool)                                                                                                 \
	X(CreateRenderPass)                                                                                                \
	X(CreateSampler)                                                                                                   \
	X(CreateSemaphore)                                                                                                 \
	X(CreateShaderModule)                                                                                              \
	X(DestroyBuffer)                                                                                                   \
	X(DestroyFramebuffer)                                                                                              \
	X(DestroyImage)                                                                                                    \
	X(DestroyImageView)                                                                                                \
	X(DestroySemaphore)                                                                                                \
	X(DestroyShaderModule)                                                                                             \
	X(DeviceWaitIdle)                                                                                                  \
	X(EndCommandBuffer)                                                                                                \
	X(FreeMemory)                                                                                                      \
	X(GetBufferMemoryRequirements)                                                                                     \
	X(GetDeviceQueue)                                                                                                  \
	X(GetFenceStatus)                                                                                                  \
	X(GetImageMemoryRequirements2)                                                                                     \
	X(GetPipelineCacheData)                                                                                            \
	X(GetQueryPoolResults)                                                                                             \
	X(MapMemory)                                                                                                       \
	X(QueueSubmit)                                                                                                     \
	X(ResetCommandPool)                                                                                                \
	X(ResetDescriptorPool)                                                                                             \
	X(ResetFences)                                                                                                     \
	X(WaitForFences)                                                                                                   \
	X(CreateSwapchainKHR)                                                                                              \
	X(DestroySwapchainKHR)                                                                                             \
	X(GetSwapchainImagesKHR)                                                                                           \
	X(AcquireNextImageKHR)                                                                                             \
	X(QueuePresentKHR)                                                                                                 \
	VULKAN_COMMANDS(X)

	struct Functions
	{
		PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
#define DECLARE(name) PFN_vk##name name;
		VULKAN_INSTANCE_FUNCTIONS(DECLARE)
		VULKAN_DEVICE_FUNCTIONS(DECLARE)
#undef DECLARE
	};

	extern Functions vk;

	// What Direct3D's side (the folder above) calls these. Metal's (host/justmtl) has its own under the same names.
	typedef VkCommandBuffer Commands; // to which drawing is added
	typedef VkSemaphore Signal;       // told when a batch is done
	typedef VkIndexType IndexType;
	constexpr IndexType kIndex16 = VK_INDEX_TYPE_UINT16, kIndex32 = VK_INDEX_TYPE_UINT32;
	extern const char* const kRendererName;

	// Of the graphics chip, for Direct3D's own lists of what it can do.
	struct ChipFacts
	{
		const char* name;
		u32 maker, number;
		u32 largestPicture, largestVolume; // a side of it, in pixels
		float largestPoint;
	};

	ChipFacts FactsOfChip();

	struct Chip
	{
		VkInstance instance;
		VkPhysicalDevice physical;
		VkDevice device;
		VkQueue queue;
		u32 family; // of the queue
		VkPhysicalDeviceProperties properties;
		VkPhysicalDeviceMemoryProperties memory;
		VkPhysicalDeviceFeatures features; // those that are on
		VkDriverId driver;
		bool canDemote;       // a pixel can be left out while its neighbours still use it
		bool hasFormatLists;  // a picture can say in which formats it is looked at
		bool hasFourBits;     // VK_FORMAT_A4R4G4B4_UNORM_PACK16
		bool canStoreNothing; // VK_ATTACHMENT_STORE_OP_NONE: what was only read isn't written back
	};

	extern Chip g_chip;

	// getProc: vkGetInstanceProcAddr of a driver that the player chose, or nullptr for the phone's own. False: there is none that will do;
	// the log tells what it lacks.
	bool OpenDriver(void* getProc);
	// Makes the device, the first time that it is asked for.
	bool OpenDevice();

	// Whether pictures of this format can be used like that.
	bool CanUse(VkFormat format, VkFormatFeatureFlags features);

	void Log(const char* format, ...) __attribute__((format(printf, 1, 2)));

	// Tells of a result that isn't good, once for each place. True: it is good.
	bool Check(VkResult result, const char* what);
} // namespace justvk
