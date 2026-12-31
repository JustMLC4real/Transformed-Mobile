#include "canvas.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace menu
{
	namespace
	{
		constexpr size_t kBytes = 4; // of a pixel

		CGFloat PartOf(Colour colour, int shift)
		{
			return CGFloat(colour >> shift & 0xFF) / 255;
		}

		CGColorSpaceRef Rgb()
		{
			static const CGColorSpaceRef s_space = CGColorSpaceCreateDeviceRGB();
			return s_space;
		}

		// places: of each colour, 0 to 1; without them they are as far from each other.
		CGGradientRef GradientOf(const std::vector<Colour>& colours, const std::vector<float>& places)
		{
			std::vector<CGFloat> parts;
			for (const Colour colour : colours)
			{
				parts.insert(parts.end(), {PartOf(colour, 16), PartOf(colour, 8), PartOf(colour, 0), PartOf(colour, 24)});
			}
			const std::vector<CGFloat> at(places.begin(), places.end());
			return CGGradientCreateWithColorComponents(Rgb(), parts.data(), at.empty() ? nullptr : at.data(), colours.size());
		}

		// A copy whose pixels (red, green, blue, alpha, multiplied by it) were changed.
		template <class Change>
		CGImageRef Changed(CGImageRef image, Change change)
		{
			const size_t width = CGImageGetWidth(image), height = CGImageGetHeight(image);
			std::vector<uint8_t> pixels(width * height * kBytes);
			const CGContextRef context = CGBitmapContextCreate(
				pixels.data(), width, height, 8, width * kBytes, Rgb(), kCGImageAlphaPremultipliedLast);
			CGContextDrawImage(context, CGRectMake(0, 0, CGFloat(width), CGFloat(height)), image);
			for (size_t at = 0; at < pixels.size(); at += kBytes)
			{
				change(&pixels[at]);
			}
			const CGImageRef result = CGBitmapContextCreateImage(context);
			CGContextRelease(context);
			return result;
		}

		CGImageRef Read(const std::string& path)
		{
			const CGDataProviderRef file = CGDataProviderCreateWithFilename(path.c_str());
			const CGImageRef image =
				file ? CGImageCreateWithPNGDataProvider(file, nullptr, true, kCGRenderingIntentDefault) : nullptr;
			CGDataProviderRelease(file);
			if (!image)
			{
				throw std::runtime_error("can't read " + path);
			}
			// (unpacked now, and not each time that it is drawn)
			const CGImageRef unpacked = Changed(image, [](uint8_t*) {});
			CGImageRelease(image);
			return unpacked;
		}
	} // namespace

	// ---- pictures

	Picture::Picture(const std::string& path) : m_image(Read(path)) {}

	Picture::~Picture()
	{
		CGImageRelease(m_image);
	}

	CGImageRef Picture::In(Colour colour) const
	{
		colour |= 0xFF000000;
		if (colour == kWhite)
		{
			return m_image;
		}
		std::unique_ptr<Picture>& coloured = m_coloured[colour];
		if (!coloured)
		{
			coloured = std::make_unique<Picture>(Changed(m_image,
				[colour](uint8_t* pixel)
				{
					for (int part = 0; part < 3; ++part)
					{
						pixel[part] = uint8_t(pixel[part] * (colour >> (16 - 8 * part) & 0xFF) / 255);
					}
				}));
		}
		return coloured->m_image;
	}

	std::unique_ptr<Picture> Picture::InDarkGrey() const
	{
		return std::make_unique<Picture>(Changed(m_image,
			[](uint8_t* pixel)
			{
				const float light = .213f * pixel[0] + .715f * pixel[1] + .072f * pixel[2];
				pixel[0] = pixel[1] = pixel[2] = uint8_t(light * .7f);
			}));
	}

	// ---- drawing

	void Canvas::Mirror(float x, float y, bool isAcross, bool isDown)
	{
		CGContextTranslateCTM(m_context, x, y);
		CGContextScaleCTM(m_context, isAcross ? -1 : 1, isDown ? -1 : 1);
		CGContextTranslateCTM(m_context, -x, -y);
	}

	void Canvas::ClipOut(const Box& box)
	{
		CGContextAddRect(m_context, CGContextGetClipBoundingBox(m_context));
		CGContextAddRect(m_context, RectOf(box));
		CGContextEOClip(m_context);
	}

	bool Canvas::Shows(const Box& box) const
	{
		return CGRectIntersectsRect(CGContextGetClipBoundingBox(m_context), RectOf(box));
	}

	CGRect Canvas::OnPixels(const Box& box) const
	{
		const CGRect pixels = CGContextConvertRectToDeviceSpace(m_context, RectOf(box));
		const CGFloat left = std::round(CGRectGetMinX(pixels)), top = std::round(CGRectGetMinY(pixels));
		const CGFloat right = std::round(CGRectGetMaxX(pixels)), bottom = std::round(CGRectGetMaxY(pixels));
		return CGContextConvertRectToUserSpace(m_context, CGRectMake(left, top, right - left, bottom - top));
	}

	void Canvas::Draw(const Picture& picture, const Box& from, const Box& to, Colour colour, bool isSmooth)
	{
		if (to.right <= to.left || to.bottom <= to.top)
		{
			return;
		}
		const CGRect place = isSmooth ? RectOf(to) : OnPixels(to);
		const CGImageRef part = CGImageCreateWithImageInRect(picture.In(colour), RectOf(from));
		CGContextSaveGState(m_context);
		CGContextSetShouldAntialias(m_context, isSmooth);
		CGContextSetInterpolationQuality(m_context, isSmooth ? kCGInterpolationHigh : kCGInterpolationMedium);
		CGContextSetAlpha(m_context, PartOf(colour, 24));
		// (Core Graphics has pictures upside down where y goes down)
		CGContextTranslateCTM(m_context, CGRectGetMinX(place), CGRectGetMaxY(place));
		CGContextScaleCTM(m_context, 1, -1);
		CGContextDrawImage(m_context, CGRectMake(0, 0, CGRectGetWidth(place), CGRectGetHeight(place)), part);
		CGContextRestoreGState(m_context);
		CGImageRelease(part);
	}

	void Canvas::SetFill(Colour colour)
	{
		CGContextSetRGBFillColor(
			m_context, PartOf(colour, 16), PartOf(colour, 8), PartOf(colour, 0), PartOf(colour, 24));
	}

	void Canvas::SetLine(Colour colour, float width)
	{
		CGContextSetRGBStrokeColor(
			m_context, PartOf(colour, 16), PartOf(colour, 8), PartOf(colour, 0), PartOf(colour, 24));
		CGContextSetLineWidth(m_context, width);
	}

	void Canvas::DrawRing(float x, float y, float radius, float width, Colour colour)
	{
		SetLine(colour, width);
		CGContextStrokeEllipseInRect(m_context, CGRectMake(x - radius, y - radius, 2 * radius, 2 * radius));
	}

	void Canvas::FillCircle(float x, float y, float radius, Colour colour)
	{
		SetFill(colour);
		CGContextFillEllipseInRect(m_context, CGRectMake(x - radius, y - radius, 2 * radius, 2 * radius));
	}

	void Canvas::AddRound(const Box& box, float radius)
	{
		if (box.Width() <= 0 || box.Height() <= 0)
		{
			return;
		}
		radius = std::min(radius, std::min(box.Width(), box.Height()) / 2);
		const CGPathRef path = CGPathCreateWithRoundedRect(RectOf(box), radius, radius, nullptr);
		CGContextAddPath(m_context, path);
		CGPathRelease(path);
	}

	void Canvas::ClipToRound(const Box& box, float radius)
	{
		AddRound(box, radius);
		CGContextClip(m_context);
	}

	void Canvas::FillRound(const Box& box, float radius, Colour colour)
	{
		SetFill(colour);
		AddRound(box, radius);
		CGContextFillPath(m_context);
	}

	void Canvas::FillRoundGradient(
		const Box& box, float radius, const std::vector<Colour>& colours, const std::vector<float>& places)
	{
		const CGGradientRef gradient = GradientOf(colours, places);
		Save();
		ClipToRound(box, radius);
		CGContextDrawLinearGradient(
			m_context, gradient, CGPointMake(box.left, box.top), CGPointMake(box.left, box.bottom), 0);
		Restore();
		CGGradientRelease(gradient);
	}

	void Canvas::FillGlow(const Box& box, float radius, Colour middle, Colour around)
	{
		const CGGradientRef gradient = GradientOf({middle, around}, {0, 1});
		const CGPoint centre = CGPointMake(box.MiddleX(), box.MiddleY());
		Save();
		ClipToRound(box, radius);
		CGContextDrawRadialGradient(
			m_context, gradient, centre, 0, centre, box.Width() * .55f, kCGGradientDrawsAfterEndLocation);
		Restore();
		CGGradientRelease(gradient);
	}

	void Canvas::DrawRoundEdge(const Box& box, float radius, float width, Colour colour)
	{
		SetLine(colour, width);
		AddRound(box, radius);
		CGContextStrokePath(m_context);
	}

	void Canvas::DrawSlant(float fromX, float fromY, float toX, float toY, float width, Colour colour)
	{
		SetLine(colour, width);
		CGContextMoveToPoint(m_context, fromX, fromY);
		CGContextAddLineToPoint(m_context, toX, toY);
		CGContextStrokePath(m_context);
	}

	void Canvas::DrawText(CTLineRef line, float x, float y, float scale, Colour colour)
	{
		Save();
		SetFill(colour);
		CGContextTranslateCTM(m_context, x, y);
		CGContextScaleCTM(m_context, scale, -scale); // (letters stand upside down where y goes down)
		CGContextSetTextMatrix(m_context, CGAffineTransformIdentity);
		CGContextSetTextPosition(m_context, 0, 0);
		CTLineDraw(line, m_context);
		Restore();
	}

	void Canvas::Fill(const Box& box, Colour colour)
	{
		SetFill(colour);
		CGContextFillRect(m_context, OnPixels(box));
	}

	void Canvas::FillGradient(const Box& box, const std::vector<Colour>& colours, bool isAcross)
	{
		const CGGradientRef gradient = GradientOf(colours, {});
		Save();
		ClipTo(box);
		const CGPoint end = isAcross ? CGPointMake(box.right, box.top) : CGPointMake(box.left, box.bottom);
		CGContextDrawLinearGradient(m_context, gradient, CGPointMake(box.left, box.top), end, 0);
		Restore();
		CGGradientRelease(gradient);
	}

	void Canvas::DrawLine(float left, float right, float y, float width, Colour colour)
	{
		Fill({left, y - width / 2, right, y + width / 2}, colour);
	}

	void Canvas::DrawTick(float x, float y, float radius)
	{
		const CGFloat colours[] = {.553, 1, .627, 1, .059, .604, .235, 1};
		const CGGradientRef gradient = CGGradientCreateWithColorComponents(Rgb(), colours, nullptr, 2);
		const CGRect circle = CGRectMake(x - radius, y - radius, 2 * radius, 2 * radius);
		const CGPoint shine = CGPointMake(x - radius * .3f, y - radius * .4f);
		Save();
		CGContextAddEllipseInRect(m_context, circle);
		CGContextClip(m_context);
		CGContextDrawRadialGradient(
			m_context, gradient, shine, 0, shine, radius * 1.4f, kCGGradientDrawsAfterEndLocation);
		Restore();
		CGGradientRelease(gradient);
		CGContextSetRGBStrokeColor(m_context, 1, 1, 1, 1);
		CGContextSetLineWidth(m_context, radius * .14f);
		CGContextStrokeEllipseInRect(m_context, circle);
		CGContextSetLineWidth(m_context, radius * .28f);
		CGContextMoveToPoint(m_context, x - radius * .46f, y + radius * .04f);
		CGContextAddLineToPoint(m_context, x - radius * .12f, y + radius * .4f);
		CGContextAddLineToPoint(m_context, x + radius * .5f, y - radius * .36f);
		CGContextStrokePath(m_context);
	}
} // namespace menu
