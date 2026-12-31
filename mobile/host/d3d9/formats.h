// How pictures are stored, and which of the game's formats the video chip can't read.
//
// Phone video chips don't know the PC's DXT pictures. There they become ASTC ones, or plain ones of 32 bits a pixel
// when the chip has no ASTC either, once the game has written them. The game goes on seeing its own format.
#pragma once
#include "dxt.h"
#include "guest.h"
#include <d3d9.h>

namespace d3d9
{
	enum class DxtStorage
	{
		kAsItIs,
		kAstc, // DXVK is asked for DXT5, which it makes as ASTC on such a chip (d3d9_format.cpp)
		kUnpacked
	};

	extern DxtStorage g_dxtStorage;

	// Looks what the video chip knows. SASRT_UNPACK=1: unpacks them on any chip.
	void ChooseDxtStorage(IDirect3D9* direct3D);

	bool IsDxt(D3DFORMAT format);
	dxt::Kind DxtKindOf(D3DFORMAT format);

	// The format to ask DXVK for.
	D3DFORMAT StoredFormat(D3DFORMAT format);

	// Whether blocks are to be converted between the game and DXVK.
	bool IsConverted(D3DFORMAT format);

	// The smallest piece a format is stored in: a pixel, or a block of them.
	struct Block
	{
		int width, height; // pixels
		int bytes;
	};

	Block BlockOf(D3DFORMAT format);

	// How many blocks it takes for so many pixels.
	inline int CountBlocks(int pixels, int blockPixels)
	{
		return (pixels + blockPixels - 1) / blockPixels;
	}
} // namespace d3d9
