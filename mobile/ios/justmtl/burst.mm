#include "burst.h"
#include "notes.h"
#include "work.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

namespace justmtl::burst
{
	namespace
	{
		constexpr u32 kBytes = 4, kSmaller = 4; // of a pixel; and only one of so many in each direction is kept
		constexpr u32 kShadowSide = 256;

		id<MTLTexture> s_shadows;
		u32 s_shadowDraws;
		u32 s_shown;

		struct Wanted
		{
			u32 first = 0, count = 0;
		};

		const Wanted& GetWanted()
		{
			static const Wanted s_wanted = []
			{
				Wanted wanted;
				if (const char* const given = getenv("SASRT_BURST"))
				{
					sscanf(given, "%u,%u", &wanted.first, &wanted.count);
				}
				return wanted;
			}();
			return s_wanted;
		}

		FILE* OpenFile(NSString* name)
		{
			NSString* const documents =
				NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
			FILE* const file = fopen([documents stringByAppendingPathComponent:name].fileSystemRepresentation, "wb");
			if (!file)
			{
				Log("%s can't be written", name.UTF8String);
			}
			return file;
		}

		// The file has the pixels only, blue first, a row after a row, a frame after a frame.
		void Write(id<MTLBuffer> pixels, u32 width, u32 height)
		{
			static FILE* const s_file = OpenFile(@"burst.raw");
			if (!s_file)
			{
				return;
			}
			std::vector<u32> row(width / kSmaller);
			for (u32 y = 0; y + kSmaller <= height; y += kSmaller)
			{
				const u32* const from = static_cast<const u32*>(pixels.contents) + size_t(y) * width;
				for (u32 x = 0; x < row.size(); ++x)
				{
					row[x] = from[x * kSmaller];
				}
				fwrite(row.data(), kBytes, row.size(), s_file);
			}
			fflush(s_file);
		}

		// The depths as greys, from near to far, in 256x256 pixels like the other file's.
		void WriteShadows(id<MTLBuffer> depths, u32 side)
		{
			static FILE* const s_file = OpenFile(@"burst_shadow.raw");
			if (!s_file)
			{
				return;
			}
			const u32 step = side / kShadowSide;
			std::vector<u32> row(kShadowSide);
			for (u32 y = 0; y < kShadowSide; ++y)
			{
				const float* const from = static_cast<const float*>(depths.contents) + size_t(y * step) * side;
				for (u32 x = 0; x < kShadowSide; ++x)
				{
					row[x] = u32(std::clamp(from[x * step], 0.f, 1.f) * 255) * 0x010101;
				}
				fwrite(row.data(), kBytes, kShadowSide, s_file);
			}
			fflush(s_file);
		}
	} // namespace

	bool IsWanted()
	{
		return GetWanted().count;
	}

	void NoteShadows(Picture& depth, u32 draws)
	{
		if (IsWanted() && depth.GetExtent().width >= 1024 && depth.GetExtent().width == depth.GetExtent().height)
		{
			s_shadows = depth.Texture();
			s_shadowDraws += draws;
		}
	}

	void Look(Picture& window)
	{
		const u32 frame = s_shown++;
		const u32 shadowDraws = std::exchange(s_shadowDraws, 0);
		if (frame < GetWanted().first || frame - GetWanted().first >= GetWanted().count)
		{
			return;
		}
		Log("BURST %u: %u drawings of shadows", frame - GetWanted().first, shadowDraws);
		const u32 width = window.GetExtent().width, height = window.GetExtent().height;
		id<MTLBuffer> const pixels = [g_chip.device newBufferWithLength:size_t(width) * height * kBytes
																options:MTLResourceStorageModeShared];
		notes::Keep([pixels, width, height, picture = window.Texture(), shadows = s_shadows] {
			id<MTLCommandBuffer> const commands = [g_chip.queue commandBuffer];
			id<MTLBlitCommandEncoder> const copy = [commands blitCommandEncoder];
			[copy copyFromTexture:picture
							 sourceSlice:0
							 sourceLevel:0
							sourceOrigin:MTLOriginMake(0, 0, 0)
							  sourceSize:MTLSizeMake(width, height, 1)
								toBuffer:pixels
					   destinationOffset:0
				  destinationBytesPerRow:width * kBytes
				destinationBytesPerImage:size_t(width) * height * kBytes];
			const u32 side = u32(shadows.width);
			id<MTLBuffer> const depths =
				shadows ? [g_chip.device newBufferWithLength:size_t(side) * side * sizeof(float)
													   options:MTLResourceStorageModeShared]
						  : nil;
			if (depths)
			{
				[copy copyFromTexture:shadows
								 sourceSlice:0
								 sourceLevel:0
								sourceOrigin:MTLOriginMake(0, 0, 0)
								  sourceSize:MTLSizeMake(side, side, 1)
									toBuffer:depths
						   destinationOffset:0
					  destinationBytesPerRow:side * sizeof(float)
					destinationBytesPerImage:size_t(side) * side * sizeof(float)];
			}
			[copy endEncoding];
			[commands addCompletedHandler:^(id<MTLCommandBuffer>) {
				Write(pixels, width, height);
				if (depths)
				{
					WriteShadows(depths, side);
				}
			}];
			[commands commit];
		});
	}
} // namespace justmtl::burst
