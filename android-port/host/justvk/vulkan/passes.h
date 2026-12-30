// The render passes of Vulkan: into which pictures is drawn, and what is done with them at the start.
#pragma once
#include "picture.h"
#include <array>

namespace justvk
{
	constexpr u32 kColours = 4;

	// The formats of all that is drawn to. Programs are made for such a set, not for the pictures themselves.
	struct TargetFormats
	{
		std::array<VkFormat, kColours> colours; // undefined: there is none
		VkFormat depth;

		bool operator==(const TargetFormats& other) const { return colours == other.colours && depth == other.depth; }
	};

	// A number for such a set, the same each time.
	u16 NumberOf(const TargetFormats& formats);
	const TargetFormats& FormatsOf(u16 number);

	struct PassKey
	{
		u16 formats;
		u8 cleared;       // a bit for each colour, and one for depth and one for the stencil after those
		bool isDepthRead; // the depth is only looked at, by the shaders too
		bool isShown;     // the first colour goes to the screen next

		bool operator<(const PassKey& other) const;
	};

	VkRenderPass FindPass(const PassKey& key);

	// Any pass for these formats: programs need one that is like it.
	inline VkRenderPass AnyPass(u16 formats)
	{
		return FindPass({formats, 0, false, false});
	}

	// views: of the colours that there are, and the depth if there is one.
	VkFramebuffer FindFramebuffer(const PassKey& step, const VkImageView* views, u32 count, u32 width, u32 height);
	void ForgetFramebuffersOf(VkImageView view);
} // namespace justvk
