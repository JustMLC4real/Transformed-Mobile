#include "passes.h"
#include "ways.h"
#include "work.h"
#include <algorithm>
#include <map>
#include <tuple>

namespace justvk
{
	namespace
	{
		constexpr u32 kViews = kColours + 1;

		std::vector<TargetFormats> s_formats;
		std::map<PassKey, VkRenderPass> s_passes;

		struct FramebufferKey
		{
			VkRenderPass pass;
			u32 width, height;
			std::array<VkImageView, kViews> views;

			bool operator<(const FramebufferKey& other) const
			{
				return std::tie(views, pass, width, height) <
					   std::tie(other.views, other.pass, other.width, other.height);
			}
		};

		std::map<FramebufferKey, VkFramebuffer> s_framebuffers;

		VkRenderPass MakePass(const PassKey& key)
		{
			const TargetFormats& formats = s_formats[key.formats];
			std::vector<VkAttachmentDescription> attachments;
			std::array<VkAttachmentReference, kColours> colours;
			const auto load = [&](u32 bit)
			{
				return key.cleared >> bit & 1 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
			};
			u32 colourCount = 0;
			for (u32 i = 0; i < kColours; ++i)
			{
				colours[i] = {VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_UNDEFINED};
				if (formats.colours[i] == VK_FORMAT_UNDEFINED)
				{
					continue;
				}
				colourCount = i + 1;
				colours[i] = {u32(attachments.size()), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
				VkAttachmentDescription colour = {};
				colour.format = formats.colours[i];
				colour.samples = VK_SAMPLE_COUNT_1_BIT;
				colour.loadOp = load(i);
				colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
				colour.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
				colour.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
				colour.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
				colour.finalLayout =
					key.isShown && !i ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
				attachments.push_back(colour);
			}
			VkAttachmentReference depth = {};
			if (formats.depth != VK_FORMAT_UNDEFINED)
			{
				const VkImageLayout layout = key.isDepthRead
												 ? VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL
												 : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
				depth = {u32(attachments.size()), layout};
				VkAttachmentDescription description = {};
				description.format = formats.depth;
				description.samples = VK_SAMPLE_COUNT_1_BIT;
				description.loadOp = load(kColours);
				description.storeOp = key.isDepthRead && g_chip.canStoreNothing ? VK_ATTACHMENT_STORE_OP_NONE
																				: VK_ATTACHMENT_STORE_OP_STORE;
				description.stencilLoadOp = load(kColours + 1);
				description.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
				description.initialLayout = description.finalLayout = layout;
				attachments.push_back(description);
			}
			VkSubpassDescription subpass = {};
			subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
			subpass.colorAttachmentCount = colourCount;
			subpass.pColorAttachments = colours.data();
			subpass.pDepthStencilAttachment = formats.depth != VK_FORMAT_UNDEFINED ? &depth : nullptr;

			// All that has to be waited for is said by Barriers. Without these, Vulkan would put in waits of its own.
			VkSubpassDependency dependencies[2] = {};
			dependencies[0].srcSubpass = dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
			for (VkSubpassDependency& dependency : dependencies)
			{
				dependency.srcStageMask = dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
			}
			VkRenderPassCreateInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
			info.attachmentCount = u32(attachments.size());
			info.pAttachments = attachments.data();
			info.subpassCount = 1;
			info.pSubpasses = &subpass;
			info.dependencyCount = 2;
			info.pDependencies = dependencies;
			VkRenderPass pass = VK_NULL_HANDLE;
			Check(vk.CreateRenderPass(g_chip.device, &info, nullptr, &pass), "vkCreateRenderPass");
			return pass;
		}
	} // namespace

	u16 NumberOf(const TargetFormats& formats)
	{
		const auto found = std::find(s_formats.begin(), s_formats.end(), formats);
		const u16 number = u16(found - s_formats.begin());
		if (found == s_formats.end())
		{
			s_formats.push_back(formats);
		}
		return number;
	}

	const TargetFormats& FormatsOf(u16 number)
	{
		return s_formats[number];
	}

	bool PassKey::operator<(const PassKey& other) const
	{
		return std::tie(formats, cleared, isDepthRead, isShown) <
			   std::tie(other.formats, other.cleared, other.isDepthRead, other.isShown);
	}

	VkRenderPass FindPass(const PassKey& key)
	{
		VkRenderPass& pass = s_passes[key];
		if (!pass)
		{
			pass = MakePass(key);
		}
		return pass;
	}

	VkFramebuffer FindFramebuffer(const PassKey& step, const VkImageView* views, u32 count, u32 width, u32 height)
	{
		// (one for any step with these formats will do, by Vulkan's rules)
		const VkRenderPass pass = g_ways.ownFrames ? FindPass(step) : AnyPass(step.formats);
		FramebufferKey key = {pass, width, height, {}};
		std::copy(views, views + count, key.views.begin());
		VkFramebuffer& framebuffer = s_framebuffers[key];
		if (!framebuffer)
		{
			VkFramebufferCreateInfo info = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
			info.renderPass = pass;
			info.attachmentCount = count;
			info.pAttachments = views;
			info.width = width;
			info.height = height;
			info.layers = 1;
			Check(vk.CreateFramebuffer(g_chip.device, &info, nullptr, &framebuffer), "vkCreateFramebuffer");
		}
		return framebuffer;
	}

	void ForgetFramebuffersOf(VkImageView view)
	{
		for (auto it = s_framebuffers.begin(); it != s_framebuffers.end();)
		{
			const auto& views = it->first.views;
			if (std::find(views.begin(), views.end(), view) != views.end())
			{
				g_work.Drop(it->second);
				it = s_framebuffers.erase(it);
			}
			else
			{
				++it;
			}
		}
	}
} // namespace justvk
