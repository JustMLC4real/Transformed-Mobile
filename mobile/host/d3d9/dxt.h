// The PC's packed pictures (DXT, also called BC1 to BC3): blocks of 4x4 pixels, which phone video chips don't know.
#pragma once
#include <cstdint>

namespace dxt
{
	const int kBlockPixels = 16;

	// A block has two end colours and says for each pixel how far it lies between them. The kinds differ in the alpha.
	enum class Kind
	{
		kDxt1, // none, or a colour that is wholly clear; 8 bytes
		kDxt3, // 4 bits for each pixel, before the colours; 16 bytes (DXT2 too)
		kDxt5  // two end values and 3 bits for each pixel, before the colours; 16 bytes (DXT4 too)
	};

	inline int BlockBytes(Kind kind)
	{
		return kind == Kind::kDxt1 ? 8 : 16;
	}

	struct Colour
	{
		uint8_t red, green, blue;
	};

	// The part of a block that holds the colours.
	struct Colours
	{
		Colour ends[2];
		bool isFirstLarger; // as numbers: how a DXT1 block says that it has no clear colour
		uint32_t choices;   // 2 bits for each pixel, the first in the lowest; 0 and 1: the ends

		int Choice(int pixel) const { return choices >> (2 * pixel) & 3; }
	};

	Colours ReadColours(Kind kind, const uint8_t* block);

	// Not for DXT1.
	void ReadAlphas(Kind kind, const uint8_t* block, uint8_t alphas[kBlockPixels]);

	// The pixels as D3DFMT_A8R8G8B8.
	void Unpack(Kind kind, const uint8_t* block, uint32_t pixels[kBlockPixels]);
} // namespace dxt
