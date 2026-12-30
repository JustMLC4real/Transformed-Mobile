// A picture in the graphics chip's memory, and what it is being used for. Before it is used for something else the chip
// has to be told, which is what Barriers does.
#pragma once
#include "formats.h"
#include "memory.h"
#include <vector>

namespace justvk
{
	enum class Kind : u8
	{
		k2D,
		kCube,
		kVolume
	};

	enum class Use : u8
	{
		kNew,    // nothing is in it yet
		kRead,   // by a pixel shader; depth can be compared with at the same time
		kColour, // drawn to
		kDepth,  // drawn to
		kCopyFrom,
		kCopyTo,
		kShow // on the screen
	};

	struct Extent
	{
		u32 width, height, depth;

		Extent At(u32 level) const;
	};

	class Picture
	{
	public:
		// isTarget: it can be drawn to.
		Picture(const Format& format, Kind kind, Extent extent, u32 levels, bool isTarget);
		// One of the window's, which has its own memory.
		Picture(const Format& format, VkImage image, Extent extent);
		~Picture();
		Picture(const Picture&) = delete;

		VkImage Image() const { return m_image; }

		const Format& GetFormat() const { return m_format; }

		Extent GetExtent() const { return m_extent; }

		u32 Levels() const { return m_levels; }

		u32 Layers() const { return m_kind == Kind::kCube ? 6 : 1; }

		Kind GetKind() const { return m_kind; }

		bool IsTarget() const { return m_isTarget; }

		// How a shader sees all of it. isSrgb: with its values made linear.
		VkImageView ReadView(bool isSrgb);
		// One level, to draw to.
		VkImageView TargetView(u32 level, u32 layer, bool isSrgb);

		// Whether it can be seen as sRGB; if not it has to be made anew (g_ways.lateFormats).
		bool HasSrgb() const { return m_hasSrgb; }

		// Whether that is possible at all: the window's pictures have one format.
		bool CanBeSrgb() const { return m_isOwn && m_format.srgb != VK_FORMAT_UNDEFINED; }

		void GiveSrgb(VkCommandBuffer commands);

		Use use = Use::kNew;
		u64 lastBatch = 0;      // that used it, other than to fill it before all else
		bool isWritten = false; // drawn to, and not yet made ready to be read (Painter)

	private:
		struct View
		{
			u32 level, layer;
			bool isTarget, isSrgb;
			VkImageView view;
		};

		void Make(bool withSrgb);
		VkImageView FindView(u32 level, u32 layer, bool isTarget, bool isSrgb);

		const Format& m_format;
		Kind m_kind;
		Extent m_extent;
		u32 m_levels;
		bool m_isTarget, m_isOwn, m_hasSrgb = false;
		VkImage m_image = VK_NULL_HANDLE;
		Memory m_memory = {};
		std::vector<View> m_views;
	};

	// How a use is called by Vulkan.
	VkImageLayout LayoutOf(const Picture& picture, Use use);

	class Barriers
	{
	public:
		void Add(Picture& picture, Use use);
		void Record(VkCommandBuffer commands);

	private:
		std::vector<VkImageMemoryBarrier> m_barriers;
		VkPipelineStageFlags m_from = 0, m_to = 0;
	};
} // namespace justvk
