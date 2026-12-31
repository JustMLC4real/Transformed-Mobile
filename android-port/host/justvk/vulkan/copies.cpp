#include "copies.h"
#include "device9.h"
#include "work.h"

namespace justvk
{
	namespace
	{
		VkBufferImageCopy CopyOf(const Format& format, const PixelBox& part, const Room& room)
		{
			const D3DBOX& box = part.box;
			VkBufferImageCopy copy = {};
			copy.bufferOffset = room.at;
			copy.bufferRowLength = part.pitch / format.blockBytes * format.blockSide;
			copy.bufferImageHeight = format.Rows(box.Bottom - box.Top) * format.blockSide;
			copy.imageSubresource = {
				format.IsDepth() ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : format.aspects, part.level, part.layer, 1};
			copy.imageOffset = {i32(box.Left), i32(box.Top), i32(box.Front)};
			copy.imageExtent = {box.Right - box.Left, box.Bottom - box.Top, box.Back - box.Front};
			return copy;
		}
	} // namespace

	void FillPart(Picture& picture, const PixelBox& part, const Room& from)
	{
		const VkBufferImageCopy copy = CopyOf(picture.GetFormat(), part, from);
		Painter& painter = g_device9->GetPainter();
		vk.CmdCopyBufferToImage(painter.CommandsToFill(picture), from.buffer, picture.Image(),
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
		painter.Filled(picture);
	}

	void ReadPart(Picture& picture, const PixelBox& part, const Room& to)
	{
		const VkBufferImageCopy copy = CopyOf(picture.GetFormat(), part, to);
		const VkCommandBuffer commands = g_device9->GetPainter().CommandsToCopy(picture, Use::kCopyFrom);
		vk.CmdCopyImageToBuffer(
			commands, picture.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.buffer, 1, &copy);
		VkMemoryBarrier forGame = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
		forGame.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		forGame.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
		vk.CmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &forGame, 0,
			nullptr, 0, nullptr);
	}

	void CopyPart(Picture& from, const PicturePart& source, Picture& to, const PicturePart& target, bool isSmooth)
	{
		Painter& painter = g_device9->GetPainter();
		painter.CommandsToCopy(from, Use::kCopyFrom);
		const VkCommandBuffer commands = painter.CommandsToCopy(to, Use::kCopyTo);
		const VkImageAspectFlags aspects = from.GetFormat().aspects & to.GetFormat().aspects;
		const VkImageSubresourceLayers fromLayer = {aspects, source.level, source.layer, 1};
		const VkImageSubresourceLayers toLayer = {aspects, target.level, target.layer, 1};
		const RECT &a = source.rect, &b = target.rect;
		const bool isSameSize = a.right - a.left == b.right - b.left && a.bottom - a.top == b.bottom - b.top;
		if (isSameSize && from.GetFormat().plain == to.GetFormat().plain)
		{
			const VkImageCopy copy = {fromLayer, {a.left, a.top, 0}, toLayer, {b.left, b.top, 0},
				{u32(a.right - a.left), u32(a.bottom - a.top), 1}};
			vk.CmdCopyImage(commands, from.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.Image(),
				VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
			return;
		}
		VkImageBlit blit = {};
		blit.srcSubresource = fromLayer;
		blit.srcOffsets[0] = {a.left, a.top, 0};
		blit.srcOffsets[1] = {a.right, a.bottom, 1};
		blit.dstSubresource = toLayer;
		blit.dstOffsets[0] = {b.left, b.top, 0};
		blit.dstOffsets[1] = {b.right, b.bottom, 1};
		vk.CmdBlitImage(commands, from.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.Image(),
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, isSmooth ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
	}

	void FillColour(Picture& picture, u32 level, u32 layer, D3DCOLOR colour)
	{
		const VkClearColorValue value = {{float(colour >> 16 & 0xFF) / 255, float(colour >> 8 & 0xFF) / 255,
			float(colour & 0xFF) / 255, float(colour >> 24) / 255}};
		const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layer, 1};
		vk.CmdClearColorImage(g_device9->GetPainter().CommandsToCopy(picture, Use::kCopyTo), picture.Image(),
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
	}
} // namespace justvk
