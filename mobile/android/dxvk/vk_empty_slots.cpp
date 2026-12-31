// Where the game leaves a slot of a shader empty, DXVK tells Vulkan so, which many Android drivers don't take
// (nullDescriptor). There a buffer slot gets 64 KB of zeroes, and a texture slot a black picture.
//
// DXVK asks for the black pictures itself (nullImage); the zeroes are put in here, on the way to the driver.
#include "vk_empty_slots.h"
#include "vk_compat.h"
#include <cstring>
#include <mutex>
#include <vector>

namespace dxvk::vkcompat
{
	namespace
	{
		PFN_vkUpdateDescriptorSets s_updateDescriptorSets;
		PFN_vkCmdBindVertexBuffers2 s_cmdBindVertexBuffers2;
		PFN_vkGetDeviceQueue s_getDeviceQueue;
		PFN_vkQueueSubmit2 s_queueSubmit2;
		PFN_vkGetDeviceProcAddr s_getDeviceProcAddr;

		std::mutex s_lock; // while the zeroes or the pictures are made

		// ---- the zeroes

		constexpr VkDeviceSize kZeroBytes = 65536;

		VkDevice s_zeroDevice; // that they were made for
		VkBuffer s_zeroBuffer;

		VkBuffer MakeZeroBuffer(const Driver& driver)
		{
			PFN_vkCreateBuffer createBuffer;
			PFN_vkGetBufferMemoryRequirements getRequirements;
			PFN_vkAllocateMemory allocateMemory;
			PFN_vkMapMemory mapMemory;
			PFN_vkUnmapMemory unmapMemory;
			PFN_vkBindBufferMemory bindMemory;
			driver.Load(createBuffer, "vkCreateBuffer");
			driver.Load(getRequirements, "vkGetBufferMemoryRequirements");
			driver.Load(allocateMemory, "vkAllocateMemory");
			driver.Load(mapMemory, "vkMapMemory");
			driver.Load(unmapMemory, "vkUnmapMemory");
			driver.Load(bindMemory, "vkBindBufferMemory");

			VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
			info.size = kZeroBytes;
			info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
						 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
			VkBuffer buffer = VK_NULL_HANDLE;
			if (createBuffer(driver.device, &info, nullptr, &buffer))
			{
				return VK_NULL_HANDLE;
			}
			VkMemoryRequirements needed;
			getRequirements(driver.device, buffer, &needed);
			const uint32_t types = needed.memoryTypeBits & g_missing.hostMemoryTypes;
			if (!types)
			{
				return VK_NULL_HANDLE;
			}
			VkMemoryAllocateInfo allocation = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
			allocation.allocationSize = needed.size;
			allocation.memoryTypeIndex = __builtin_ctz(types);
			VkDeviceMemory memory = VK_NULL_HANDLE;
			void* data = nullptr;
			if (allocateMemory(driver.device, &allocation, nullptr, &memory) ||
				mapMemory(driver.device, memory, 0, VK_WHOLE_SIZE, 0, &data))
			{
				return VK_NULL_HANDLE;
			}
			std::memset(data, 0, kZeroBytes);
			unmapMemory(driver.device, memory);
			bindMemory(driver.device, buffer, memory, 0);
			return buffer;
		}

		// False: they couldn't be made.
		bool PrepareZeroBuffer(const Driver& driver)
		{
			std::lock_guard lock(s_lock);
			if (s_zeroDevice == driver.device && s_zeroBuffer)
			{
				return true;
			}
			const VkBuffer buffer = MakeZeroBuffer(driver);
			if (!buffer)
			{
				return false;
			}
			s_zeroDevice = driver.device;
			s_zeroBuffer = buffer;
			return true;
		}

		void VKAPI_CALL CmdBindVertexBuffers2(VkCommandBuffer commands, uint32_t first, uint32_t count,
			const VkBuffer* buffers, const VkDeviceSize* offsets, const VkDeviceSize* sizes,
			const VkDeviceSize* strides)
		{
			constexpr uint32_t kMost = 32;
			if (count > kMost)
			{
				s_cmdBindVertexBuffers2(commands, first, count, buffers, offsets, sizes, strides);
				return;
			}
			VkBuffer ownBuffers[kMost];
			VkDeviceSize ownOffsets[kMost], ownSizes[kMost];
			for (uint32_t i = 0; i < count; i++)
			{
				if (buffers[i])
				{
					ownBuffers[i] = buffers[i];
					ownOffsets[i] = offsets[i];
					ownSizes[i] = sizes ? sizes[i] : VK_WHOLE_SIZE;
				}
				else
				{
					ownBuffers[i] = s_zeroBuffer;
					ownOffsets[i] = 0;
					ownSizes[i] = kZeroBytes;
				}
			}
			s_cmdBindVertexBuffers2(commands, first, count, ownBuffers, ownOffsets, ownSizes, strides);
		}

		bool IsEmpty(const VkWriteDescriptorSet& write)
		{
			switch (write.descriptorType)
			{
			case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
			case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
			case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
				return write.pImageInfo && !write.pImageInfo->imageView;
			case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
			case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
				return write.pTexelBufferView && !*write.pTexelBufferView;
			case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
			case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
				return write.pBufferInfo && !write.pBufferInfo->buffer;
			default:
				return false;
			}
		}

		// An empty buffer slot gets the zeroes. An empty texture slot has its black picture already (nullImage); what
		// is still empty here (texel buffers, storage images) is left unwritten.
		void VKAPI_CALL UpdateDescriptorSets(VkDevice device, uint32_t writeCount, const VkWriteDescriptorSet* writes,
			uint32_t copyCount, const VkCopyDescriptorSet* copies)
		{
			thread_local std::vector<VkWriteDescriptorSet> own;
			own.clear();
			const VkDescriptorBufferInfo zeroes = {s_zeroBuffer, 0, kZeroBytes};
			for (uint32_t i = 0; i < writeCount; i++)
			{
				const VkWriteDescriptorSet& write = writes[i];
				const bool isBuffer = write.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ||
									  write.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
				if (!IsEmpty(write))
				{
					own.push_back(write);
				}
				else if (isBuffer && s_zeroBuffer)
				{
					own.push_back(write);
					own.back().pBufferInfo = &zeroes;
				}
			}
			if (!own.empty() || copyCount)
			{
				s_updateDescriptorSets(device, uint32_t(own.size()), own.data(), copyCount, copies);
			}
		}

		// ---- the black pictures

		// Made with the device, of one pixel each. The commands that make them black go ahead of the first ones on the
		// queue that draws.
		struct BlackPictures
		{
			VkDevice device;
			VkImage images[3]; // by VkImageType: one, two and three dimensions; the second has the six sides of a cube
			VkImageView views[VK_IMAGE_VIEW_TYPE_CUBE_ARRAY + 1]; // by VkImageViewType
			VkCommandBuffer fill;                                 // empty once it has been sent
			VkQueue queue;
		};

		BlackPictures s_black;

		constexpr VkFormat kBlackFormat = VK_FORMAT_R8G8B8A8_UNORM;
		constexpr uint32_t kCubeSides = 6;

		class BlackMaker
		{
		public:
			explicit BlackMaker(const Driver& driver) : m_device(driver.device)
			{
				driver.Load(m_createImage, "vkCreateImage");
				driver.Load(m_getRequirements, "vkGetImageMemoryRequirements");
				driver.Load(m_allocateMemory, "vkAllocateMemory");
				driver.Load(m_bindMemory, "vkBindImageMemory");
				driver.Load(m_createView, "vkCreateImageView");
				driver.Load(m_createPool, "vkCreateCommandPool");
				driver.Load(m_allocateCommands, "vkAllocateCommandBuffers");
				driver.Load(m_begin, "vkBeginCommandBuffer");
				driver.Load(m_end, "vkEndCommandBuffer");
				driver.Load(m_barrier, "vkCmdPipelineBarrier2");
				driver.Load(m_clear, "vkCmdClearColorImage");
			}

			// False: something couldn't be made.
			bool Make(uint32_t family, BlackPictures& black)
			{
				if (!StartCommands(family, black.fill))
				{
					return false;
				}
				for (const VkImageType type : {VK_IMAGE_TYPE_1D, VK_IMAGE_TYPE_2D, VK_IMAGE_TYPE_3D})
				{
					const uint32_t layers = type == VK_IMAGE_TYPE_2D ? kCubeSides : 1;
					if (!MakeImage(type, layers, black.images[type]))
					{
						return false;
					}
					Fill(black.fill, black.images[type], layers);
				}
				m_end(black.fill);
				for (const VkImageViewType type : {VK_IMAGE_VIEW_TYPE_1D, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_VIEW_TYPE_3D,
						 VK_IMAGE_VIEW_TYPE_CUBE, VK_IMAGE_VIEW_TYPE_1D_ARRAY, VK_IMAGE_VIEW_TYPE_2D_ARRAY})
				{
					if (!MakeView(type, black.images[ImageTypeOf(type)], black.views[type]))
					{
						return false;
					}
				}
				return true;
			}

		private:
			static VkImageType ImageTypeOf(VkImageViewType type)
			{
				switch (type)
				{
				case VK_IMAGE_VIEW_TYPE_1D:
				case VK_IMAGE_VIEW_TYPE_1D_ARRAY:
					return VK_IMAGE_TYPE_1D;
				case VK_IMAGE_VIEW_TYPE_3D:
					return VK_IMAGE_TYPE_3D;
				default:
					return VK_IMAGE_TYPE_2D;
				}
			}

			bool StartCommands(uint32_t family, VkCommandBuffer& commands)
			{
				VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
				poolInfo.queueFamilyIndex = family;
				VkCommandPool pool = VK_NULL_HANDLE;
				if (m_createPool(m_device, &poolInfo, nullptr, &pool))
				{
					return false;
				}
				VkCommandBufferAllocateInfo allocation = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
				allocation.commandPool = pool;
				allocation.commandBufferCount = 1;
				if (m_allocateCommands(m_device, &allocation, &commands))
				{
					return false;
				}
				VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
				begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
				m_begin(commands, &begin);
				return true;
			}

			bool MakeImage(VkImageType type, uint32_t layers, VkImage& image)
			{
				VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
				info.imageType = type;
				info.format = kBlackFormat;
				info.extent = {1, 1, 1};
				info.mipLevels = 1;
				info.arrayLayers = layers;
				info.samples = VK_SAMPLE_COUNT_1_BIT;
				info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
				if (layers == kCubeSides)
				{
					info.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
				}
				if (m_createImage(m_device, &info, nullptr, &image))
				{
					return false;
				}
				VkMemoryRequirements needed;
				m_getRequirements(m_device, image, &needed);
				VkMemoryAllocateInfo allocation = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
				allocation.allocationSize = needed.size;
				allocation.memoryTypeIndex = __builtin_ctz(needed.memoryTypeBits);
				VkDeviceMemory memory = VK_NULL_HANDLE;
				return !m_allocateMemory(m_device, &allocation, nullptr, &memory) &&
					   !m_bindMemory(m_device, image, memory, 0);
			}

			void Fill(VkCommandBuffer commands, VkImage image, uint32_t layers)
			{
				VkImageMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
				barrier.image = image;
				barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers};
				barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
				VkDependencyInfo dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
				dependency.imageMemoryBarrierCount = 1;
				dependency.pImageMemoryBarriers = &barrier;

				barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
				barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
				barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
				m_barrier(commands, &dependency);

				const VkClearColorValue black = {{0.0f, 0.0f, 0.0f, 1.0f}};
				m_clear(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &barrier.subresourceRange);

				barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
				barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
				barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
				barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
				barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
				m_barrier(commands, &dependency);
			}

			bool MakeView(VkImageViewType type, VkImage image, VkImageView& view)
			{
				VkImageViewCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
				info.viewType = type;
				info.format = kBlackFormat;
				info.subresourceRange = {
					VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, type == VK_IMAGE_VIEW_TYPE_CUBE ? kCubeSides : 1};
				info.image = image;
				return !m_createView(m_device, &info, nullptr, &view);
			}

			VkDevice m_device;
			PFN_vkCreateImage m_createImage;
			PFN_vkGetImageMemoryRequirements m_getRequirements;
			PFN_vkAllocateMemory m_allocateMemory;
			PFN_vkBindImageMemory m_bindMemory;
			PFN_vkCreateImageView m_createView;
			PFN_vkCreateCommandPool m_createPool;
			PFN_vkAllocateCommandBuffers m_allocateCommands;
			PFN_vkBeginCommandBuffer m_begin;
			PFN_vkEndCommandBuffer m_end;
			PFN_vkCmdPipelineBarrier2 m_barrier;
			PFN_vkCmdClearColorImage m_clear;
		};

		void VKAPI_CALL GetDeviceQueue(VkDevice device, uint32_t family, uint32_t index, VkQueue* queue)
		{
			s_getDeviceQueue(device, family, index, queue);
			if (!*queue || family != g_missing.graphicsFamily)
			{
				return;
			}
			BlackMaker maker({device, s_getDeviceProcAddr});
			std::lock_guard lock(s_lock);
			if (s_black.device == device)
			{
				return;
			}
			BlackPictures black = {};
			black.device = device;
			black.queue = *queue;
			if (maker.Make(family, black))
			{
				s_black = black;
			}
		}

		// DXVK holds the queue's lock here.
		VkResult VKAPI_CALL QueueSubmit2(VkQueue queue, uint32_t count, const VkSubmitInfo2* submits, VkFence fence)
		{
			if (s_black.fill && queue == s_black.queue)
			{
				VkCommandBufferSubmitInfo fill = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
				fill.commandBuffer = s_black.fill;
				s_black.fill = VK_NULL_HANDLE;
				VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
				submit.commandBufferInfoCount = 1;
				submit.pCommandBufferInfos = &fill;
				const VkResult result = s_queueSubmit2(queue, 1, &submit, VK_NULL_HANDLE);
				if (result)
				{
					return result;
				}
			}
			return s_queueSubmit2(queue, count, submits, fence);
		}
	} // namespace

	VkDescriptorImageInfo nullImage(VkImageViewType type)
	{
		VkDescriptorImageInfo info = {};
		const bool isKnown = uint32_t(type) <= VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
		if (g_missing.nullDescriptor && isKnown && s_black.views[type])
		{
			info.imageView = s_black.views[type];
			info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		}
		return info;
	}

	VkBuffer ZeroBuffer()
	{
		return s_zeroBuffer;
	}

	PFN_vkVoidFunction EmptySlotsProc(const Driver& driver, const char* name)
	{
		const auto is = [name](const char* other)
		{
			return !std::strcmp(name, other);
		};
		if (is("vkUpdateDescriptorSets"))
		{
			driver.Load(s_updateDescriptorSets, name);
			return AsProc(&UpdateDescriptorSets);
		}
		if (is("vkCmdBindVertexBuffers2"))
		{
			driver.Load(s_cmdBindVertexBuffers2, name);
			return PrepareZeroBuffer(driver) ? AsProc(&CmdBindVertexBuffers2) : nullptr;
		}
		if (is("vkGetDeviceQueue"))
		{
			driver.Load(s_getDeviceQueue, name);
			s_getDeviceProcAddr = driver.get;
			return AsProc(&GetDeviceQueue);
		}
		if (is("vkQueueSubmit2"))
		{
			driver.Load(s_queueSubmit2, name);
			return AsProc(&QueueSubmit2);
		}
		return nullptr;
	}
} // namespace dxvk::vkcompat
