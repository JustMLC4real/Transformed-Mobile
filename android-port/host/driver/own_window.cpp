#include "own_window.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <media/NdkImageReader.h>
#include <mutex>
#include <pthread.h>
#include <string>
#include <thread>
#include <vector>

namespace driver
{
	namespace
	{
		constexpr uint32_t kFrames = 3; // one that is drawn, one on its way, and one that waits for the screen
		constexpr VkFormat kFormat = VK_FORMAT_R8G8B8A8_UNORM;
		constexpr uint32_t kBytesInPixel = 4;

		ANativeWindow* s_window;          // the real one, of the last surface
		std::atomic<bool> s_isWindowGone; // the app went to the back: the renderer has to make a new surface
		OwnWindowNeeds s_needs;

		struct Functions
		{
			PFN_vkCreateImage createImage;
			PFN_vkDestroyImage destroyImage;
			PFN_vkGetImageMemoryRequirements getImageMemory;
			PFN_vkBindImageMemory bindImage;
			PFN_vkCreateBuffer createBuffer;
			PFN_vkDestroyBuffer destroyBuffer;
			PFN_vkGetBufferMemoryRequirements getBufferMemory;
			PFN_vkBindBufferMemory bindBuffer;
			PFN_vkAllocateMemory allocateMemory;
			PFN_vkFreeMemory freeMemory;
			PFN_vkMapMemory mapMemory;
			PFN_vkInvalidateMappedMemoryRanges invalidateMemory;
			PFN_vkCreateCommandPool createPool;
			PFN_vkDestroyCommandPool destroyPool;
			PFN_vkAllocateCommandBuffers allocateCommands;
			PFN_vkBeginCommandBuffer beginCommands;
			PFN_vkEndCommandBuffer endCommands;
			PFN_vkCmdPipelineBarrier cmdBarrier;
			PFN_vkCmdCopyImageToBuffer cmdCopyImageToBuffer;
			PFN_vkCreateFence createFence;
			PFN_vkDestroyFence destroyFence;
			PFN_vkWaitForFences waitForFences;
			PFN_vkResetFences resetFences;
			PFN_vkGetDeviceQueue getQueue;
			PFN_vkQueueSubmit submit;
			PFN_vkQueueSubmit2 submit2;

			void Load(const Driver& driver)
			{
				driver.Load(createImage, "vkCreateImage");
				driver.Load(destroyImage, "vkDestroyImage");
				driver.Load(getImageMemory, "vkGetImageMemoryRequirements");
				driver.Load(bindImage, "vkBindImageMemory");
				driver.Load(createBuffer, "vkCreateBuffer");
				driver.Load(destroyBuffer, "vkDestroyBuffer");
				driver.Load(getBufferMemory, "vkGetBufferMemoryRequirements");
				driver.Load(bindBuffer, "vkBindBufferMemory");
				driver.Load(allocateMemory, "vkAllocateMemory");
				driver.Load(freeMemory, "vkFreeMemory");
				driver.Load(mapMemory, "vkMapMemory");
				driver.Load(invalidateMemory, "vkInvalidateMappedMemoryRanges");
				driver.Load(createPool, "vkCreateCommandPool");
				driver.Load(destroyPool, "vkDestroyCommandPool");
				driver.Load(allocateCommands, "vkAllocateCommandBuffers");
				driver.Load(beginCommands, "vkBeginCommandBuffer");
				driver.Load(endCommands, "vkEndCommandBuffer");
				driver.Load(cmdBarrier, "vkCmdPipelineBarrier");
				driver.Load(cmdCopyImageToBuffer, "vkCmdCopyImageToBuffer");
				driver.Load(createFence, "vkCreateFence");
				driver.Load(destroyFence, "vkDestroyFence");
				driver.Load(waitForFences, "vkWaitForFences");
				driver.Load(resetFences, "vkResetFences");
				driver.Load(getQueue, "vkGetDeviceQueue");
				driver.Load(submit, "vkQueueSubmit");
			}
		};

		Functions vk;
		std::mutex s_queueLock; // the renderer gives work to the queue on another thread than asks for a frame

		struct Frame
		{
			VkImage image = VK_NULL_HANDLE;
			VkBuffer copy = VK_NULL_HANDLE;
			VkDeviceMemory imageMemory = VK_NULL_HANDLE, copyMemory = VK_NULL_HANDLE;
			const uint8_t* pixels = nullptr; // of the copy
			VkCommandBuffer commands = VK_NULL_HANDLE;
			VkFence isCopied = VK_NULL_HANDLE;
			bool isFree = true;
		};

		int LowestBit(uint32_t bits)
		{
			return bits ? __builtin_ctz(bits) : -1;
		}

		class OwnWindow
		{
		public:
			OwnWindow(VkDevice device, ANativeWindow* window) : m_device(device), m_window(window)
			{
				ANativeWindow_acquire(window);
			}

			~OwnWindow()
			{
				if (m_thread.joinable())
				{
					{
						std::lock_guard<std::mutex> hold(m_lock);
						m_isEnding = true;
					}
					m_changed.notify_all();
					m_thread.join();
				}
				for (const Frame& frame : m_frames)
				{
					vk.destroyFence(m_device, frame.isCopied, nullptr);
					vk.destroyImage(m_device, frame.image, nullptr);
					vk.destroyBuffer(m_device, frame.copy, nullptr);
					vk.freeMemory(m_device, frame.imageMemory, nullptr);
					vk.freeMemory(m_device, frame.copyMemory, nullptr);
				}
				vk.destroyPool(m_device, m_pool, nullptr);
				ANativeWindow_release(m_window);
			}

			VkResult Make(const VkSwapchainCreateInfoKHR& info)
			{
				m_size = info.imageExtent;
				VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
				pool.queueFamilyIndex = s_needs.family;
				VkResult result = vk.createPool(m_device, &pool, nullptr, &m_pool);
				vk.getQueue(m_device, s_needs.family, 0, &m_queue);
				for (Frame& frame : m_frames)
				{
					result = result == VK_SUCCESS ? MakeFrame(frame, info) : result;
				}
				if (result != VK_SUCCESS)
				{
					return result;
				}
				// (a picture that is turned already for a screen that stands upright)
				const bool isTurned = info.preTransform == VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
				ANativeWindow_setBuffersGeometry(
					m_window, int(m_size.width), int(m_size.height), AHARDWAREBUFFER_FORMAT_R8G8B8X8_UNORM);
				ANativeWindow_setBuffersTransform(
					m_window, isTurned ? ANATIVEWINDOW_TRANSFORM_ROTATE_90 : ANATIVEWINDOW_TRANSFORM_IDENTITY);
				m_thread = std::thread([this] { ShowFrames(); });
				return VK_SUCCESS;
			}

			void Images(uint32_t* count, VkImage* images) const
			{
				for (uint32_t i = 0; images && i < std::min(*count, kFrames); ++i)
				{
					images[i] = m_frames[i].image;
				}
				*count = kFrames;
			}

			VkResult Acquire(VkSemaphore semaphore, VkFence fence, uint32_t* index)
			{
				{
					std::unique_lock<std::mutex> hold(m_lock);
					m_changed.wait(hold, [this] { return m_frames[m_next].isFree || m_isLost; });
					if (m_isLost)
					{
						return VK_ERROR_SURFACE_LOST_KHR;
					}
					m_frames[m_next].isFree = false;
				}
				*index = m_next;
				m_next = (m_next + 1) % kFrames;
				VkSubmitInfo info = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
				info.signalSemaphoreCount = semaphore ? 1 : 0;
				info.pSignalSemaphores = &semaphore;
				std::lock_guard<std::mutex> hold(s_queueLock);
				return vk.submit(m_queue, 1, &info, fence);
			}

			VkResult Present(uint32_t index, const VkPresentInfoKHR& present)
			{
				const std::vector<VkPipelineStageFlags> stages(
					present.waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
				VkSubmitInfo info = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
				info.waitSemaphoreCount = present.waitSemaphoreCount;
				info.pWaitSemaphores = present.pWaitSemaphores;
				info.pWaitDstStageMask = stages.data();
				info.commandBufferCount = 1;
				info.pCommandBuffers = &m_frames[index].commands;
				{
					std::lock_guard<std::mutex> hold(s_queueLock);
					const VkResult result = vk.submit(m_queue, 1, &info, m_frames[index].isCopied);
					if (result != VK_SUCCESS)
					{
						return result;
					}
				}
				std::lock_guard<std::mutex> hold(m_lock);
				m_toShow.push_back(index);
				m_changed.notify_all();
				return m_isLost ? VK_ERROR_SURFACE_LOST_KHR : VK_SUCCESS;
			}

		private:
			VkResult GiveMemory(const VkMemoryRequirements& needed, uint32_t types, VkDeviceMemory* memory) const
			{
				VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
				const uint32_t wanted = needed.memoryTypeBits & types;
				info.allocationSize = needed.size;
				info.memoryTypeIndex = uint32_t(LowestBit(wanted ? wanted : needed.memoryTypeBits));
				return vk.allocateMemory(m_device, &info, nullptr, memory);
			}

			VkResult MakeFrame(Frame& frame, const VkSwapchainCreateInfoKHR& info)
			{
				VkImageCreateInfo image = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
				image.imageType = VK_IMAGE_TYPE_2D;
				image.format = info.imageFormat;
				image.extent = {m_size.width, m_size.height, 1};
				image.mipLevels = image.arrayLayers = 1;
				image.samples = VK_SAMPLE_COUNT_1_BIT;
				image.usage = info.imageUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
				VkMemoryRequirements needed;
				VkResult result = vk.createImage(m_device, &image, nullptr, &frame.image);
				if (result != VK_SUCCESS)
				{
					return result;
				}
				vk.getImageMemory(m_device, frame.image, &needed);
				if ((result = GiveMemory(needed, ~s_needs.hostTypes, &frame.imageMemory)) != VK_SUCCESS ||
					(result = vk.bindImage(m_device, frame.image, frame.imageMemory, 0)) != VK_SUCCESS)
				{
					return result;
				}

				VkBufferCreateInfo buffer = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
				buffer.size = VkDeviceSize(m_size.width) * m_size.height * kBytesInPixel;
				buffer.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
				if ((result = vk.createBuffer(m_device, &buffer, nullptr, &frame.copy)) != VK_SUCCESS)
				{
					return result;
				}
				vk.getBufferMemory(m_device, frame.copy, &needed);
				void* pixels = nullptr;
				if ((result = GiveMemory(needed, CopyMemoryTypes(needed), &frame.copyMemory)) != VK_SUCCESS ||
					(result = vk.bindBuffer(m_device, frame.copy, frame.copyMemory, 0)) != VK_SUCCESS ||
					(result = vk.mapMemory(m_device, frame.copyMemory, 0, VK_WHOLE_SIZE, 0, &pixels)) != VK_SUCCESS)
				{
					return result;
				}
				frame.pixels = static_cast<const uint8_t*>(pixels);

				const VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
				result = vk.createFence(m_device, &fence, nullptr, &frame.isCopied);
				return result == VK_SUCCESS ? RecordCopy(frame) : result;
			}

			// The processor reads other memory than cached one very slowly.
			static uint32_t CopyMemoryTypes(const VkMemoryRequirements& needed)
			{
				const uint32_t cached = needed.memoryTypeBits & s_needs.cachedTypes;
				return cached ? cached : s_needs.hostTypes;
			}

			VkResult RecordCopy(Frame& frame) const
			{
				VkCommandBufferAllocateInfo allocate = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
				allocate.commandPool = m_pool;
				allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
				allocate.commandBufferCount = 1;
				const VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
				VkResult result = vk.allocateCommands(m_device, &allocate, &frame.commands);
				if (result != VK_SUCCESS || (result = vk.beginCommands(frame.commands, &begin)) != VK_SUCCESS)
				{
					return result;
				}
				VkImageMemoryBarrier barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
				barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
				barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
				barrier.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
				barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
				barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
				barrier.image = frame.image;
				barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
				vk.cmdBarrier(frame.commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
					nullptr, 0, nullptr, 1, &barrier);

				VkBufferImageCopy region = {};
				region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
				region.imageExtent = {m_size.width, m_size.height, 1};
				vk.cmdCopyImageToBuffer(
					frame.commands, frame.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, frame.copy, 1, &region);

				std::swap(barrier.oldLayout, barrier.newLayout);
				barrier.srcAccessMask = 0;
				barrier.dstAccessMask = 0;
				VkBufferMemoryBarrier read = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
				read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
				read.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
				read.srcQueueFamilyIndex = read.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
				read.buffer = frame.copy;
				read.size = VK_WHOLE_SIZE;
				vk.cmdBarrier(frame.commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
					VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 1, &read, 1,
					&barrier);
				return vk.endCommands(frame.commands);
			}

			// ---- on a thread of its own

			void ShowFrames()
			{
				pthread_setname_np(pthread_self(), "own-window");
				while (true)
				{
					uint32_t index;
					{
						std::unique_lock<std::mutex> hold(m_lock);
						m_changed.wait(hold, [this] { return !m_toShow.empty() || m_isEnding; });
						if (m_toShow.empty())
						{
							return;
						}
						index = m_toShow.front();
						m_toShow.pop_front();
					}
					Frame& frame = m_frames[index];
					const bool isCopied =
						vk.waitForFences(m_device, 1, &frame.isCopied, VK_TRUE, ~uint64_t(0)) == VK_SUCCESS;
					vk.resetFences(m_device, 1, &frame.isCopied);
					const bool isShown = isCopied && Show(frame);
					{
						std::lock_guard<std::mutex> hold(m_lock);
						frame.isFree = true;
						m_isLost = m_isLost || !isShown;
						s_isWindowGone = s_isWindowGone || m_isLost;
					}
					m_changed.notify_all();
				}
			}

			// false: the window has gone.
			bool Show(const Frame& frame) const
			{
				VkMappedMemoryRange range = {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
				range.memory = frame.copyMemory;
				range.size = VK_WHOLE_SIZE;
				vk.invalidateMemory(m_device, 1, &range);
				ANativeWindow_Buffer to;
				if (ANativeWindow_lock(m_window, &to, nullptr) != 0) // (waits for the screen, too)
				{
					return false;
				}
				const size_t line = size_t(m_size.width) * kBytesInPixel, lineThere = size_t(to.stride) * kBytesInPixel;
				const size_t lines = std::min<size_t>(m_size.height, size_t(to.height));
				if (line == lineThere)
				{
					std::memcpy(to.bits, frame.pixels, line * lines);
				}
				else
				{
					for (size_t y = 0; y < lines; ++y)
					{
						std::memcpy(static_cast<uint8_t*>(to.bits) + y * lineThere, frame.pixels + y * line,
							std::min(line, lineThere));
					}
				}
				return ANativeWindow_unlockAndPost(m_window) == 0;
			}

			const VkDevice m_device;
			ANativeWindow* const m_window;
			VkExtent2D m_size = {};
			VkQueue m_queue = VK_NULL_HANDLE;
			VkCommandPool m_pool = VK_NULL_HANDLE;
			uint32_t m_next = 0;

			std::mutex m_lock; // guards what follows, and which frames are free
			std::condition_variable m_changed;
			Frame m_frames[kFrames];
			std::deque<uint32_t> m_toShow;
			bool m_isLost = false, m_isEnding = false;
			std::thread m_thread;
		};

		// ---- in the place of the driver's

		OwnWindow* Of(VkSwapchainKHR swapchain)
		{
			return reinterpret_cast<OwnWindow*>(swapchain);
		}

		VkResult VKAPI_CALL CreateSwapchain(VkDevice device, const VkSwapchainCreateInfoKHR* info,
			const VkAllocationCallbacks*, VkSwapchainKHR* swapchain)
		{
			if (s_isWindowGone)
			{
				return VK_ERROR_SURFACE_LOST_KHR;
			}
			if (info->imageFormat != kFormat || !s_window)
			{
				Tell(("The own window: can't show format " + std::to_string(info->imageFormat)).c_str());
				return VK_ERROR_INITIALIZATION_FAILED;
			}
			auto* const own = new OwnWindow(device, s_window);
			const VkResult result = own->Make(*info);
			if (result != VK_SUCCESS)
			{
				delete own;
				return result;
			}
			Tell("The frames go to the window without the driver");
			*swapchain = reinterpret_cast<VkSwapchainKHR>(own);
			return VK_SUCCESS;
		}

		void VKAPI_CALL DestroySwapchain(VkDevice, VkSwapchainKHR swapchain, const VkAllocationCallbacks*)
		{
			delete Of(swapchain);
		}

		VkResult VKAPI_CALL GetSwapchainImages(VkDevice, VkSwapchainKHR swapchain, uint32_t* count, VkImage* images)
		{
			Of(swapchain)->Images(count, images);
			return VK_SUCCESS;
		}

		VkResult VKAPI_CALL AcquireNextImage(
			VkDevice, VkSwapchainKHR swapchain, uint64_t, VkSemaphore semaphore, VkFence fence, uint32_t* index)
		{
			return Of(swapchain)->Acquire(semaphore, fence, index);
		}

		VkResult VKAPI_CALL QueuePresent(VkQueue, const VkPresentInfoKHR* info)
		{
			return Of(info->pSwapchains[0])->Present(info->pImageIndices[0], *info); // (there is one)
		}

		VkResult VKAPI_CALL QueueSubmit(VkQueue queue, uint32_t count, const VkSubmitInfo* infos, VkFence fence)
		{
			std::lock_guard<std::mutex> hold(s_queueLock);
			return vk.submit(queue, count, infos, fence);
		}

		VkResult VKAPI_CALL QueueSubmit2(VkQueue queue, uint32_t count, const VkSubmitInfo2* infos, VkFence fence)
		{
			std::lock_guard<std::mutex> hold(s_queueLock);
			return vk.submit2(queue, count, infos, fence);
		}
	} // namespace

	ANativeWindow* UnseenWindow(ANativeWindow* real)
	{
		if (!real)
		{
			return nullptr;
		}
		const uint64_t kUse = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT;
		static AImageReader* s_reader;
		AImageReader_delete(s_reader); // (the renderer has let go of the surface before it)
		s_reader = nullptr;
		s_window = real;
		s_isWindowGone = false;
		ANativeWindow* unseen = nullptr;
		const bool isMade = AImageReader_newWithUsage(ANativeWindow_getWidth(real), ANativeWindow_getHeight(real),
								AIMAGE_FORMAT_RGBA_8888, kUse, int(kFrames), &s_reader) == AMEDIA_OK &&
							AImageReader_getWindow(s_reader, &unseen) == AMEDIA_OK;
		return isMade ? unseen : nullptr;
	}

	PFN_vkVoidFunction OwnWindowProc(
		const Driver& driver, const OwnWindowNeeds& needs, const char* name, PFN_vkVoidFunction given)
	{
		const auto is = [name](const char* other)
		{
			return !std::strcmp(name, other);
		};
		if (is("vkCreateSwapchainKHR"))
		{
			s_needs = needs;
			vk.Load(driver);
			return AsProc(CreateSwapchain);
		}
		if (is("vkQueueSubmit2"))
		{
			vk.submit2 = reinterpret_cast<PFN_vkQueueSubmit2>(given);
			return AsProc(QueueSubmit2);
		}
		return is("vkDestroySwapchainKHR")     ? AsProc(DestroySwapchain)
			   : is("vkGetSwapchainImagesKHR") ? AsProc(GetSwapchainImages)
			   : is("vkAcquireNextImageKHR")   ? AsProc(AcquireNextImage)
			   : is("vkQueuePresentKHR")       ? AsProc(QueuePresent)
			   : is("vkQueueSubmit")           ? AsProc(QueueSubmit)
											   : given;
	}
} // namespace driver
