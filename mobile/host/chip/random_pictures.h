#pragma once
#include "painter.h"

namespace chip
{
	// Paints pictures of which only a number is given: a row of quads, each with some of Direct3D's states as they were
	// and some others. What must come out is worked out here. This finds what nobody thought of. Gives how many
	// pictures are wrong each of three times; what is left of the first of them that still goes wrong is told in the
	// log.
	int RandomPictures(Painter& painter);
} // namespace chip
