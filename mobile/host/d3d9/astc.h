// DXT blocks as ASTC blocks of 4x4 pixels, for phone video chips, which know ASTC and not DXT.
#pragma once
#include "dxt.h"

namespace astc
{
	const int kBlockBytes = 16;

	// block and out may be the same 16 bytes.
	void FromDxt(dxt::Kind kind, const uint8_t* block, uint8_t* out);

	// The least alpha that a pixel can get of a block that this made. 255: all of it is solid.
	int LeastAlpha(const uint8_t* block);
} // namespace astc
