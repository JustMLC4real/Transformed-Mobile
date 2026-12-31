// Draws an icon out of the steps that app_icon.py gives, to a .png of so many pixels.
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	constexpr CGFloat kWhole = 108, kShown = 72; // of the drawing, what Android shows of it

	CGColorRef ColourOf(const std::string& hex)
	{
		const unsigned long all = strtoul(hex.c_str(), nullptr, 16);
		return CGColorCreateSRGB(CGFloat(all >> 16 & 0xFF) / 255, CGFloat(all >> 8 & 0xFF) / 255, CGFloat(all & 0xFF) / 255, 1);
	}

	void DrawBack(CGContextRef context, const std::vector<CGColorRef>& colours)
	{
		const CFArrayRef both =
			CFArrayCreate(nullptr, const_cast<const void**>(reinterpret_cast<const void* const*>(colours.data())),
				CFIndex(colours.size()), &kCFTypeArrayCallBacks);
		const CGGradientRef gradient = CGGradientCreateWithColors(nullptr, both, nullptr);
		const CGFloat first = (kWhole - kShown) / 2, last = first + kShown;
		CGContextDrawLinearGradient(context, gradient, CGPointMake(first, first), CGPointMake(last, last), 0);
	}
} // namespace

int main(int count, char** words)
{
	if (count != 4)
	{
		return 2;
	}
	const size_t size = size_t(atoi(words[3]));
	const CGContextRef context = CGBitmapContextCreate(nullptr, size, size, 8, 0,
		CGColorSpaceCreateWithName(kCGColorSpaceSRGB), kCGImageAlphaNoneSkipLast);
	const CGFloat scale = CGFloat(size) / kShown, first = (kWhole - kShown) / 2;
	CGContextTranslateCTM(context, 0, CGFloat(size));
	CGContextScaleCTM(context, scale, -scale);
	CGContextTranslateCTM(context, -first, -first);
	std::vector<CGColorRef> back;
	std::ifstream steps(words[1]);
	for (std::string line; std::getline(steps, line);)
	{
		std::istringstream parts(line);
		std::string kind, colour;
		parts >> kind;
		CGFloat at[6] = {};
		if (kind == "back" || kind == "fill")
		{
			parts >> colour;
		}
		for (CGFloat& number : at)
		{
			parts >> number;
		}
		if (kind == "back")
		{
			back.push_back(ColourOf(colour));
			if (back.size() == 2)
			{
				DrawBack(context, back);
			}
		}
		else if (kind == "fill")
		{
			CGContextSetFillColorWithColor(context, ColourOf(colour));
			CGContextFillPath(context);
		}
		else if (kind == "m")
		{
			CGContextMoveToPoint(context, at[0], at[1]);
		}
		else if (kind == "l")
		{
			CGContextAddLineToPoint(context, at[0], at[1]);
		}
		else if (kind == "c")
		{
			CGContextAddCurveToPoint(context, at[0], at[1], at[2], at[3], at[4], at[5]);
		}
		else
		{
			CGContextClosePath(context);
		}
	}
	const CFURLRef url = CFURLCreateFromFileSystemRepresentation(
		nullptr, reinterpret_cast<const UInt8*>(words[2]), CFIndex(std::string(words[2]).size()), false);
	const CGImageDestinationRef file = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
	CGImageDestinationAddImage(file, CGBitmapContextCreateImage(context), nullptr);
	return CGImageDestinationFinalize(file) ? 0 : 1;
}
