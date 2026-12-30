#pragma once
#include "guest.h"
#include <d3d9.h>

namespace d3d9
{
	// A part of a picture that the game is writing or reading. It has a copy, which goes to DXVK's memory when it is
	// unlocked: in another format where the video chip doesn't know the game's. Rows are rows of blocks where a format
	// has those.
	struct PictureLock
	{
		u32 part;                 // which of the texture's pictures it is
		u8* real;                 // DXVK's own memory
		int realPitch, realSlice; // from row to row, and from slice to slice
		u8* copy;
		int copyPitch; // the copy's slices follow each other without a gap
		int rows, slices;
		int rowBytes;      // of a row's own; the pitch can be larger
		int width, height; // pixels
		D3DFORMAT dxt;     // the copy's format, when the real one has another; else 0
		bool isReadOnly;

		size_t CopyBytes() const { return size_t(copyPitch) * rows * slices; }

		u8* CopyRow(int slice, int row) const { return copy + size_t(copyPitch) * (rows * slice + row); }

		u8* RealRow(int slice, int row) const { return real + size_t(realSlice) * slice + size_t(realPitch) * row; }
	};
} // namespace d3d9
