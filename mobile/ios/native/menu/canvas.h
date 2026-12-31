// What the start screen is drawn with: pictures and parts of them, colours and clips, on Apple's Core Graphics. Places are from
// the top left. It runs on a Mac as well (dev/ios/menu_pictures.py).
#pragma once
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace menu
{
	typedef uint32_t Colour; // alpha, red, green, blue

	constexpr Colour kWhite = 0xFFFFFFFF;

	struct Box
	{
		float left, top, right, bottom;

		float Width() const { return right - left; }

		float Height() const { return bottom - top; }

		float MiddleX() const { return (left + right) / 2; }

		float MiddleY() const { return (top + bottom) / 2; }

		bool Has(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
	};

	class Picture
	{
	public:
		// A .png. Throws std::runtime_error when it can't be read.
		explicit Picture(const std::string& path);
		explicit Picture(CGImageRef image) : m_image(image) {}
		~Picture();
		Picture(const Picture&) = delete;

		float Width() const { return float(CGImageGetWidth(m_image)); }

		float Height() const { return float(CGImageGetHeight(m_image)); }

		Box Whole() const { return {0, 0, Width(), Height()}; }

		// With its colours multiplied by this one, whose alpha doesn't count.
		CGImageRef In(Colour colour) const;
		std::unique_ptr<Picture> InDarkGrey() const;

	private:
		CGImageRef const m_image;
		mutable std::map<Colour, std::unique_ptr<Picture>> m_coloured;
	};

	class Canvas
	{
	public:
		// The context has its y going down already, and takes the menu's units.
		explicit Canvas(CGContextRef context) : m_context(context) {}

		void Save() { CGContextSaveGState(m_context); }

		void Restore() { CGContextRestoreGState(m_context); }

		void Move(float x, float y) { CGContextTranslateCTM(m_context, x, y); }

		// What is drawn from now on, until Restore, is seen so much through.
		void Fade(float shown) { CGContextSetAlpha(m_context, shown); }

		// Around this place.
		void Mirror(float x, float y, bool isAcross, bool isDown);
		void ClipTo(const Box& box) { CGContextClipToRect(m_context, RectOf(box)); }

		void ClipOut(const Box& box);
		bool Shows(const Box& box) const; // whether something of it is within what is drawn now
		void ClipToRound(const Box& box, float radius);

		// isSmooth: with soft edges. The pieces of one part have to join, so those are without.
		void Draw(const Picture& picture, const Box& from, const Box& to, Colour colour = kWhite, bool isSmooth = false);
		void Fill(const Box& box, Colour colour);
		// From the first colour above to the last below, or from the left to the right.
		void FillGradient(const Box& box, const std::vector<Colour>& colours, bool isAcross = false);
		void DrawLine(float left, float right, float y, float width, Colour colour);
		void DrawRing(float x, float y, float radius, float width, Colour colour);
		void FillCircle(float x, float y, float radius, Colour colour);
		void FillRound(const Box& box, float radius, Colour colour);
		// From above to below; places: of each colour, 0 to 1.
		void FillRoundGradient(
			const Box& box, float radius, const std::vector<Colour>& colours, const std::vector<float>& places);
		void FillGlow(const Box& box, float radius, Colour middle, Colour around);
		void DrawRoundEdge(const Box& box, float radius, float width, Colour colour);
		void DrawSlant(float fromX, float fromY, float toX, float toY, float width, Colour colour);
		// A line in letters of the device itself, that stands on y; each of its units becomes so many of the menu's.
		void DrawText(CTLineRef line, float x, float y, float scale, Colour colour);
		void DrawTick(float x, float y, float radius); // the green mark of what is chosen

	private:
		void SetFill(Colour colour);
		void SetLine(Colour colour, float width);
		void AddRound(const Box& box, float radius);
		static CGRect RectOf(const Box& box) { return CGRectMake(box.left, box.top, box.Width(), box.Height()); }

		// Its edges moved to whole pixels: pieces that join leave no line between them then.
		CGRect OnPixels(const Box& box) const;

		CGContextRef const m_context;
	};
} // namespace menu
