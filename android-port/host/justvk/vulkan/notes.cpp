#include "notes.h"
#include "programs.h"
#include "work.h"
#include <algorithm>
#include <cstring>
#include <mutex>
#include <tuple>
#include <vector>

namespace justvk::notes
{
	namespace
	{
		constexpr size_t kPage = 32 << 10; // (a frame has some ten of them: the other thread starts early in it)
		constexpr size_t kPagesKept = 64;
		constexpr u32 kMostWrites = shader::kSamplers;

		Functions s_driver; // its own functions
		std::unique_ptr<Page> s_page;
		std::mutex s_spareLock;
		std::vector<std::unique_ptr<Page>> s_spare;

		constexpr size_t Whole(size_t size)
		{
			return (size + sizeof(u64) - 1) & ~(sizeof(u64) - 1);
		}

		std::unique_ptr<Page> MakePage(size_t least)
		{
			if (least <= kPage)
			{
				std::lock_guard<std::mutex> hold(s_spareLock);
				if (!s_spare.empty())
				{
					std::unique_ptr<Page> page = std::move(s_spare.back());
					s_spare.pop_back();
					return page;
				}
			}
			return std::make_unique<Page>(std::max(least, kPage));
		}

		void* Take(size_t size)
		{
			void* place = s_page ? s_page->Take(size) : nullptr;
			if (!place)
			{
				if (s_page)
				{
					g_work.SendNotes();
				}
				s_page = MakePage(size);
				place = s_page->Take(size);
			}
			return place;
		}

		// What each command starts with.
		struct Note
		{
			void (*carryOut)(const Note& note);
			size_t size;
		};

		// What a command points to: kept with it, as the caller's is gone by then.
		template <class T>
		struct Many
		{
			const T* data;
			size_t count;

			size_t Size() const { return data ? Whole(count * sizeof(T)) : 0; }

			const T* CopyTo(u8*& place) const
			{
				if (!data)
				{
					return nullptr;
				}
				memcpy(place, data, count * sizeof(T));
				const T* const copy = reinterpret_cast<const T*>(place);
				place += Size();
				return copy;
			}
		};

		template <class Call, class... T>
		struct NoteOf : Note
		{
			Call call;
			std::tuple<const T*...> many;

			static void CarryOut(const Note& note)
			{
				const NoteOf& own = static_cast<const NoteOf&>(note);
				std::apply(own.call, own.many);
			}
		};

		// call: gives the command to the driver, with the copies of what it points to.
		template <class Call, class... T>
		void Keep(const Call& call, const Many<T>&... many)
		{
			typedef NoteOf<Call, T...> Own;
			static_assert(std::is_trivially_copyable_v<Call> && alignof(Own) <= alignof(u64));
			const size_t size = (Whole(sizeof(Own)) + ... + many.Size());
			u8* const place = static_cast<u8*>(Take(size));
			u8* after = place + Whole(sizeof(Own));
			new (place) Own{{Own::CarryOut, size}, call, {many.CopyTo(after)...}};
		}

		// ---- the commands, called as Vulkan's own

		// (The driver of Android 10's emulator gets stuck when one thread begins a list that another writes.)
		VkResult VKAPI_CALL BeginCommandBuffer(VkCommandBuffer commands, const VkCommandBufferBeginInfo* info)
		{
			Keep(
				[commands, flags = info->flags]
				{
					VkCommandBufferBeginInfo own = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
					own.flags = flags;
					Check(s_driver.BeginCommandBuffer(commands, &own), "vkBeginCommandBuffer");
				});
			return VK_SUCCESS;
		}

		// (That driver also lets a list go ahead of what another thread put in its sets.) Each write is of one thing.
		void VKAPI_CALL UpdateDescriptorSets(
			VkDevice device, u32 count, const VkWriteDescriptorSet* writes, u32, const VkCopyDescriptorSet*)
		{
			VkDescriptorImageInfo images[kMostWrites] = {};
			VkDescriptorBufferInfo buffers[kMostWrites] = {};
			for (u32 i = 0; i < count; ++i)
			{
				images[i] = writes[i].pImageInfo ? *writes[i].pImageInfo : images[i];
				buffers[i] = writes[i].pBufferInfo ? *writes[i].pBufferInfo : buffers[i];
			}
			Keep(
				[device, count](const VkWriteDescriptorSet* writes, const VkDescriptorImageInfo* images,
					const VkDescriptorBufferInfo* buffers)
				{
					VkWriteDescriptorSet own[kMostWrites];
					for (u32 i = 0; i < count; ++i)
					{
						own[i] = writes[i];
						own[i].pImageInfo = &images[i];
						own[i].pBufferInfo = &buffers[i];
					}
					s_driver.UpdateDescriptorSets(device, count, own, 0, nullptr);
				},
				Many<VkWriteDescriptorSet>{writes, count}, Many<VkDescriptorImageInfo>{images, count},
				Many<VkDescriptorBufferInfo>{buffers, count});
		}

		void VKAPI_CALL CmdBeginQuery(VkCommandBuffer to, VkQueryPool pool, u32 index, VkQueryControlFlags flags)
		{
			Keep([=] { s_driver.CmdBeginQuery(to, pool, index, flags); });
		}

		void VKAPI_CALL CmdBeginRenderPass(VkCommandBuffer to, const VkRenderPassBeginInfo* info, VkSubpassContents how)
		{
			Keep(
				[to, how, info = *info](const VkClearValue* clears)
				{
					VkRenderPassBeginInfo own = info;
					own.pClearValues = clears;
					s_driver.CmdBeginRenderPass(to, &own, how);
				},
				Many<VkClearValue>{info->pClearValues, info->clearValueCount});
		}

		void VKAPI_CALL CmdBindDescriptorSets(VkCommandBuffer to, VkPipelineBindPoint point, VkPipelineLayout layout,
			u32 first, u32 count, const VkDescriptorSet* sets, u32 placeCount, const u32* places)
		{
			Keep([=](const VkDescriptorSet* sets, const u32* places)
				{ s_driver.CmdBindDescriptorSets(to, point, layout, first, count, sets, placeCount, places); },
				Many<VkDescriptorSet>{sets, count}, Many<u32>{places, placeCount});
		}

		void VKAPI_CALL CmdBindIndexBuffer(VkCommandBuffer to, VkBuffer buffer, VkDeviceSize at, VkIndexType type)
		{
			Keep([=] { s_driver.CmdBindIndexBuffer(to, buffer, at, type); });
		}

		void VKAPI_CALL CmdBindPipeline(VkCommandBuffer to, VkPipelineBindPoint point, VkPipeline pipeline)
		{
			Keep([=] { s_driver.CmdBindPipeline(to, point, pipeline); });
		}

		void VKAPI_CALL CmdBindVertexBuffers(
			VkCommandBuffer to, u32 first, u32 count, const VkBuffer* buffers, const VkDeviceSize* places)
		{
			Keep([=](const VkBuffer* buffers, const VkDeviceSize* places)
				{ s_driver.CmdBindVertexBuffers(to, first, count, buffers, places); }, Many<VkBuffer>{buffers, count},
				Many<VkDeviceSize>{places, count});
		}

		void VKAPI_CALL CmdBlitImage(VkCommandBuffer to, VkImage from, VkImageLayout fromLayout, VkImage into,
			VkImageLayout intoLayout, u32 count, const VkImageBlit* parts, VkFilter filter)
		{
			Keep([=](const VkImageBlit* parts)
				{ s_driver.CmdBlitImage(to, from, fromLayout, into, intoLayout, count, parts, filter); },
				Many<VkImageBlit>{parts, count});
		}

		void VKAPI_CALL CmdClearAttachments(VkCommandBuffer to, u32 count, const VkClearAttachment* attachments,
			u32 rectCount, const VkClearRect* rects)
		{
			Keep([=](const VkClearAttachment* attachments, const VkClearRect* rects)
				{ s_driver.CmdClearAttachments(to, count, attachments, rectCount, rects); },
				Many<VkClearAttachment>{attachments, count}, Many<VkClearRect>{rects, rectCount});
		}

		void VKAPI_CALL CmdClearColorImage(VkCommandBuffer to, VkImage image, VkImageLayout layout,
			const VkClearColorValue* colour, u32 count, const VkImageSubresourceRange* ranges)
		{
			Keep([=](const VkClearColorValue* colour, const VkImageSubresourceRange* ranges)
				{ s_driver.CmdClearColorImage(to, image, layout, colour, count, ranges); },
				Many<VkClearColorValue>{colour, 1}, Many<VkImageSubresourceRange>{ranges, count});
		}

		void VKAPI_CALL CmdClearDepthStencilImage(VkCommandBuffer to, VkImage image, VkImageLayout layout,
			const VkClearDepthStencilValue* value, u32 count, const VkImageSubresourceRange* ranges)
		{
			Keep([=](const VkClearDepthStencilValue* value, const VkImageSubresourceRange* ranges)
				{ s_driver.CmdClearDepthStencilImage(to, image, layout, value, count, ranges); },
				Many<VkClearDepthStencilValue>{value, 1}, Many<VkImageSubresourceRange>{ranges, count});
		}

		void VKAPI_CALL CmdCopyBufferToImage(VkCommandBuffer to, VkBuffer from, VkImage image, VkImageLayout layout,
			u32 count, const VkBufferImageCopy* parts)
		{
			Keep([=](const VkBufferImageCopy* parts)
				{ s_driver.CmdCopyBufferToImage(to, from, image, layout, count, parts); },
				Many<VkBufferImageCopy>{parts, count});
		}

		void VKAPI_CALL CmdCopyImage(VkCommandBuffer to, VkImage from, VkImageLayout fromLayout, VkImage into,
			VkImageLayout intoLayout, u32 count, const VkImageCopy* parts)
		{
			Keep([=](const VkImageCopy* parts)
				{ s_driver.CmdCopyImage(to, from, fromLayout, into, intoLayout, count, parts); },
				Many<VkImageCopy>{parts, count});
		}

		void VKAPI_CALL CmdCopyImageToBuffer(VkCommandBuffer to, VkImage from, VkImageLayout layout, VkBuffer buffer,
			u32 count, const VkBufferImageCopy* parts)
		{
			Keep([=](const VkBufferImageCopy* parts)
				{ s_driver.CmdCopyImageToBuffer(to, from, layout, buffer, count, parts); },
				Many<VkBufferImageCopy>{parts, count});
		}

		void VKAPI_CALL CmdDraw(VkCommandBuffer to, u32 vertices, u32 instances, u32 firstVertex, u32 firstInstance)
		{
			Keep([=] { s_driver.CmdDraw(to, vertices, instances, firstVertex, firstInstance); });
		}

		void VKAPI_CALL CmdDrawIndexed(
			VkCommandBuffer to, u32 indices, u32 instances, u32 firstIndex, i32 firstVertex, u32 firstInstance)
		{
			Keep([=] { s_driver.CmdDrawIndexed(to, indices, instances, firstIndex, firstVertex, firstInstance); });
		}

		void VKAPI_CALL CmdEndQuery(VkCommandBuffer to, VkQueryPool pool, u32 index)
		{
			Keep([=] { s_driver.CmdEndQuery(to, pool, index); });
		}

		void VKAPI_CALL CmdEndRenderPass(VkCommandBuffer to)
		{
			Keep([=] { s_driver.CmdEndRenderPass(to); });
		}

		void VKAPI_CALL CmdPipelineBarrier(VkCommandBuffer to, VkPipelineStageFlags from, VkPipelineStageFlags until,
			VkDependencyFlags flags, u32 count, const VkMemoryBarrier* all, u32 bufferCount,
			const VkBufferMemoryBarrier* buffers, u32 imageCount, const VkImageMemoryBarrier* images)
		{
			Keep(
				[=](const VkMemoryBarrier* all, const VkBufferMemoryBarrier* buffers,
					const VkImageMemoryBarrier* images)
				{
					s_driver.CmdPipelineBarrier(
						to, from, until, flags, count, all, bufferCount, buffers, imageCount, images);
				},
				Many<VkMemoryBarrier>{all, count}, Many<VkBufferMemoryBarrier>{buffers, bufferCount},
				Many<VkImageMemoryBarrier>{images, imageCount});
		}

		void VKAPI_CALL CmdPushConstants(
			VkCommandBuffer to, VkPipelineLayout layout, VkShaderStageFlags stages, u32 at, u32 size, const void* data)
		{
			Keep([=](const u8* data) { s_driver.CmdPushConstants(to, layout, stages, at, size, data); },
				Many<u8>{static_cast<const u8*>(data), size});
		}

		void VKAPI_CALL CmdResetQueryPool(VkCommandBuffer to, VkQueryPool pool, u32 first, u32 count)
		{
			Keep([=] { s_driver.CmdResetQueryPool(to, pool, first, count); });
		}

		void VKAPI_CALL CmdSetBlendConstants(VkCommandBuffer to, const float* colour)
		{
			Keep([=](const float* colour) { s_driver.CmdSetBlendConstants(to, colour); }, Many<float>{colour, 4});
		}

		void VKAPI_CALL CmdSetDepthBias(VkCommandBuffer to, float bias, float most, float slope)
		{
			Keep([=] { s_driver.CmdSetDepthBias(to, bias, most, slope); });
		}

		void VKAPI_CALL CmdSetScissor(VkCommandBuffer to, u32 first, u32 count, const VkRect2D* scissors)
		{
			Keep([=](const VkRect2D* scissors) { s_driver.CmdSetScissor(to, first, count, scissors); },
				Many<VkRect2D>{scissors, count});
		}

		void VKAPI_CALL CmdSetStencilCompareMask(VkCommandBuffer to, VkStencilFaceFlags faces, u32 mask)
		{
			Keep([=] { s_driver.CmdSetStencilCompareMask(to, faces, mask); });
		}

		void VKAPI_CALL CmdSetStencilReference(VkCommandBuffer to, VkStencilFaceFlags faces, u32 value)
		{
			Keep([=] { s_driver.CmdSetStencilReference(to, faces, value); });
		}

		void VKAPI_CALL CmdSetStencilWriteMask(VkCommandBuffer to, VkStencilFaceFlags faces, u32 mask)
		{
			Keep([=] { s_driver.CmdSetStencilWriteMask(to, faces, mask); });
		}

		void VKAPI_CALL CmdSetViewport(VkCommandBuffer to, u32 first, u32 count, const VkViewport* viewports)
		{
			Keep([=](const VkViewport* viewports) { s_driver.CmdSetViewport(to, first, count, viewports); },
				Many<VkViewport>{viewports, count});
		}

		void VKAPI_CALL CmdWriteTimestamp(
			VkCommandBuffer to, VkPipelineStageFlagBits stage, VkQueryPool pool, u32 index)
		{
			Keep([=] { s_driver.CmdWriteTimestamp(to, stage, pool, index); });
		}
	} // namespace

	void* Page::Take(size_t size)
	{
		if (m_used + size > m_size)
		{
			return nullptr;
		}
		void* const place = m_data.get() + m_used / sizeof(u64);
		m_used += size;
		return place;
	}

	void Page::CarryOut()
	{
		for (size_t at = 0; at < m_used;)
		{
			const Note& note = *reinterpret_cast<const Note*>(m_data.get() + at / sizeof(u64));
			at += note.size;
			note.carryOut(note);
		}
		m_used = 0;
	}

	bool Page::IsUsual() const
	{
		return m_size == kPage;
	}

	void Start()
	{
		s_driver = vk;
#define NOTED(name) vk.name = name;
		VULKAN_COMMANDS(NOTED)
#undef NOTED
	}

	std::unique_ptr<Page> TakePage()
	{
		return s_page && !s_page->IsEmpty() ? std::move(s_page) : nullptr;
	}

	void GiveBack(std::unique_ptr<Page> page)
	{
		std::lock_guard<std::mutex> hold(s_spareLock);
		if (page->IsUsual() && s_spare.size() < kPagesKept)
		{
			s_spare.push_back(std::move(page));
		}
	}
} // namespace justvk::notes
