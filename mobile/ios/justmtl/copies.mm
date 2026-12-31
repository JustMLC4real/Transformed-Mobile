#include "copies.h"
#include "device9.h"
#include "least_alpha.h"
#include "quads.h"
#include "work.h"

namespace justmtl
{
	namespace
	{
		MTLOrigin OriginOf(const D3DBOX& box)
		{
			return MTLOriginMake(box.Left, box.Top, box.Front);
		}

		MTLSize SizeOf(const D3DBOX& box)
		{
			return MTLSizeMake(box.Right - box.Left, box.Bottom - box.Top, box.Back - box.Front);
		}

		u64 SliceBytes(const Format& format, const PixelBox& part)
		{
			return u64(part.pitch) * format.Rows(part.box.Bottom - part.box.Top);
		}
	} // namespace

	void FillPart(Picture& picture, const PixelBox& part, const Room& from)
	{
		const Format& format = picture.GetFormat();
		picture.leastAlpha = std::min(picture.leastAlpha, LeastAlphaOf(format, part, from.data));
		[g_device9->GetPainter().CopiesToFill(picture) copyFromBuffer:from.buffer
														 sourceOffset:from.at
													sourceBytesPerRow:part.pitch
												  sourceBytesPerImage:SliceBytes(format, part)
														   sourceSize:SizeOf(part.box)
															toTexture:picture.Texture()
													 destinationSlice:part.layer
													 destinationLevel:part.level
													destinationOrigin:OriginOf(part.box)];
		picture.hasContent = true;
	}

	void ReadPart(Picture& picture, const PixelBox& part, const Room& to)
	{
		const Format& format = picture.GetFormat();
		[g_device9->GetPainter().CopiesOf(picture) copyFromTexture:picture.Texture()
													   sourceSlice:part.layer
													   sourceLevel:part.level
													  sourceOrigin:OriginOf(part.box)
														sourceSize:SizeOf(part.box)
														  toBuffer:to.buffer
												 destinationOffset:to.at
											destinationBytesPerRow:part.pitch
										  destinationBytesPerImage:SliceBytes(format, part)];
	}

	void CopyPart(Picture& from, const PicturePart& source, Picture& to, const PicturePart& target, bool isSmooth)
	{
		Painter& painter = g_device9->GetPainter();
		const RECT &a = source.rect, &b = target.rect;
		const bool isSameSize = a.right - a.left == b.right - b.left && a.bottom - a.top == b.bottom - b.top;
		painter.CopiesOf(from);
		id<MTLBlitCommandEncoder> const copies = painter.CopiesOf(to);
		to.hasContent = true;
		to.leastAlpha = 0;
		if (!isSameSize || from.GetFormat().plain != to.GetFormat().plain)
		{
			DrawCopy(from, source, to, target, isSmooth);
			return;
		}
		const auto copy = [&](id<MTLTexture> of, id<MTLTexture> into)
		{
			[copies copyFromTexture:of
						sourceSlice:source.layer
						sourceLevel:source.level
					   sourceOrigin:MTLOriginMake(NSUInteger(a.left), NSUInteger(a.top), 0)
						 sourceSize:MTLSizeMake(NSUInteger(a.right - a.left), NSUInteger(a.bottom - a.top), 1)
						  toTexture:into
				   destinationSlice:target.layer
				   destinationLevel:target.level
				  destinationOrigin:MTLOriginMake(NSUInteger(b.left), NSUInteger(b.top), 0)];
		};
		copy(from.Texture(), to.Texture());
		if (from.hasStencilContent && to.GetFormat().hasStencil)
		{
			copy(from.Stencil(), to.Stencil());
			to.hasStencilContent = true;
		}
	}

	void FillColour(Picture& picture, u32 level, u32 layer, D3DCOLOR colour)
	{
		g_device9->GetPainter().ClearAlone(picture, level, layer, colour);
	}
} // namespace justmtl
