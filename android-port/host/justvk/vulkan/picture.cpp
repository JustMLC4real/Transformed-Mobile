#include "picture.h"
#include "device9.h"
#include "passes.h"
#include "ways.h"
#include "work.h"
#include <algorithm>

namespace justvk
{
	namespace
	{
		struct UseInfo
		{
			VkPipelineStageFlags stages;
			VkAccessFlags reads, writes;
		};

		constexpr VkPipelineStageFlags kDepthTests =
			VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;

		// (no vertex shader of the game reads a picture, so the vertices of a step never wait for the pixels before it)
		UseInfo InfoOf(const Picture& picture, Use use)
		{
			const bool isDepth = picture.GetFormat().IsDepth();
			switch (use)
			{
			case Use::kRead:
				return {VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | (isDepth ? kDepthTests : 0),
					VkAccessFlags(
						VK_ACCESS_SHADER_READ_BIT | (isDepth ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT : 0)),
					VkAccessFlags(isDepth ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT : 0)}; // (of its stencil)
			case Use::kColour:
				return {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
					VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT};
			case Use::kDepth:
				return {kDepthTests, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
					VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
			case Use::kCopyFrom:
				return {VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0};
			case Use::kCopyTo:
				return {VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT};
			default: // nothing is waited for: a window's picture comes with a semaphore
				return {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0};
			}
		}
	} // namespace

	Extent Extent::At(u32 level) const
	{
		return {std::max(width >> level, 1u), std::max(height >> level, 1u), std::max(depth >> level, 1u)};
	}

	// ---- Picture

	Picture::Picture(const Format& format, Kind kind, Extent extent, u32 levels, bool isTarget)
		: m_format(format), m_kind(kind), m_extent(extent), m_levels(levels), m_isTarget(isTarget), m_isOwn(true)
	{
		Make(!(isTarget && g_ways.lateFormats));
	}

	Picture::Picture(const Format& format, VkImage image, Extent extent)
		: m_format(format), m_kind(Kind::k2D), m_extent(extent), m_levels(1), m_isTarget(true), m_isOwn(false),
		  m_image(image)
	{
	}

	Picture::~Picture()
	{
		if (g_device9)
		{
			g_device9->GetPainter().Forget(*this);
		}
		for (const View& view : m_views)
		{
			ForgetFramebuffersOf(view.view);
			g_work.Drop(view.view);
		}
		if (m_isOwn)
		{
			g_work.Drop(m_image, m_memory);
		}
	}

	void Picture::Make(bool withSrgb)
	{
		m_hasSrgb = withSrgb && m_format.srgb != VK_FORMAT_UNDEFINED;
		VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		info.flags = (m_hasSrgb ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0) |
					 (m_kind == Kind::kCube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0);
		info.imageType = m_kind == Kind::kVolume ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
		info.format = m_format.plain;
		info.extent = {m_extent.width, m_extent.height, m_extent.depth};
		info.mipLevels = m_levels;
		info.arrayLayers = Layers();
		info.samples = VK_SAMPLE_COUNT_1_BIT;
		info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		if (m_isTarget)
		{
			info.usage |=
				m_format.IsDepth() ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
		}
		// With the list of its two formats a chip can still pack it.
		const VkFormat formats[] = {m_format.plain, m_format.srgb};
		VkImageFormatListCreateInfo list = {VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO};
		list.viewFormatCount = 2;
		list.pViewFormats = formats;
		if (m_hasSrgb && g_chip.hasFormatLists)
		{
			info.pNext = &list;
		}
		if (Check(vk.CreateImage(g_chip.device, &info, nullptr, &m_image), "vkCreateImage"))
		{
			m_memory = TakeMemory(m_image);
		}
	}

	VkImageView Picture::FindView(u32 level, u32 layer, bool isTarget, bool isSrgb)
	{
		for (const View& view : m_views)
		{
			if (view.level == level && view.layer == layer && view.isTarget == isTarget && view.isSrgb == isSrgb)
			{
				return view.view;
			}
		}
		VkImageViewCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		info.image = m_image;
		info.format = isSrgb ? m_format.srgb : m_format.plain;
		if (isTarget)
		{
			info.viewType = VK_IMAGE_VIEW_TYPE_2D;
			info.subresourceRange = {m_format.aspects, level, 1, layer, 1};
		}
		else
		{
			info.viewType = m_kind == Kind::k2D     ? VK_IMAGE_VIEW_TYPE_2D
							: m_kind == Kind::kCube ? VK_IMAGE_VIEW_TYPE_CUBE
													: VK_IMAGE_VIEW_TYPE_3D;
			info.components = m_format.parts;
			info.subresourceRange = {
				m_format.IsDepth() ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : m_format.aspects, 0, m_levels, 0,
				Layers()};
		}
		VkImageView view = VK_NULL_HANDLE;
		Check(vk.CreateImageView(g_chip.device, &info, nullptr, &view), "vkCreateImageView");
		m_views.push_back({level, layer, isTarget, isSrgb, view});
		return view;
	}

	VkImageView Picture::ReadView(bool isSrgb)
	{
		return FindView(0, 0, false, isSrgb && m_hasSrgb);
	}

	VkImageView Picture::TargetView(u32 level, u32 layer, bool isSrgb)
	{
		return FindView(level, layer, true, isSrgb && m_hasSrgb);
	}

	void Picture::GiveSrgb(VkCommandBuffer commands)
	{
		if (m_hasSrgb || !CanBeSrgb())
		{
			return;
		}
		// The old one lives on in a picture of its own until the copy is made.
		Picture old(m_format, m_image, m_extent);
		old.m_kind = m_kind;
		old.m_levels = m_levels;
		old.use = use;
		std::swap(old.m_views, m_views);
		const Memory memory = m_memory;
		Make(true);
		if (use != Use::kNew)
		{
			use = Use::kNew;
			Barriers barriers;
			barriers.Add(old, Use::kCopyFrom);
			barriers.Add(*this, Use::kCopyTo);
			barriers.Record(commands);
			std::vector<VkImageCopy> copies;
			for (u32 level = 0; level < m_levels; ++level)
			{
				const Extent extent = m_extent.At(level);
				const VkImageSubresourceLayers all = {m_format.aspects, level, 0, Layers()};
				copies.push_back({all, {}, all, {}, {extent.width, extent.height, extent.depth}});
			}
			vk.CmdCopyImage(commands, old.m_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_image,
				VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, u32(copies.size()), copies.data());
		}
		g_work.Drop(old.m_image, memory);
	}

	// ---- Barriers

	VkImageLayout LayoutOf(const Picture& picture, Use use)
	{
		switch (use)
		{
		case Use::kRead:
			return picture.GetFormat().IsDepth() ? VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL
												 : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		case Use::kColour:
			return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		case Use::kDepth:
			return VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		case Use::kCopyFrom:
			return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		case Use::kCopyTo:
			return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		case Use::kShow:
			return VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		default:
			return VK_IMAGE_LAYOUT_UNDEFINED;
		}
	}

	void Barriers::Add(Picture& picture, Use use)
	{
		const UseInfo from = InfoOf(picture, picture.use), to = InfoOf(picture, use);
		if (picture.use == use && !from.writes)
		{
			return;
		}
		VkImageMemoryBarrier barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
		barrier.srcAccessMask = from.writes;
		barrier.dstAccessMask = to.reads | to.writes;
		barrier.oldLayout = LayoutOf(picture, picture.use);
		barrier.newLayout = LayoutOf(picture, use);
		barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.image = picture.Image();
		barrier.subresourceRange = {picture.GetFormat().aspects, 0, picture.Levels(), 0, picture.Layers()};
		m_barriers.push_back(barrier);
		m_from |= from.stages;
		m_to |= to.stages;
		picture.use = use;
	}

	void Barriers::Record(VkCommandBuffer commands)
	{
		if (!m_barriers.empty())
		{
			vk.CmdPipelineBarrier(
				commands, m_from, m_to, 0, 0, nullptr, 0, nullptr, u32(m_barriers.size()), m_barriers.data());
			m_barriers.clear();
			m_from = m_to = 0;
		}
	}
} // namespace justvk
