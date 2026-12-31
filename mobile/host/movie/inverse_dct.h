#pragma once

namespace movie
{
	// Turns 8x8 coefficients, row after row, into the 8x8 points they stand for (the inverse cosine transform).
	void InverseDct(int* block);
} // namespace movie
