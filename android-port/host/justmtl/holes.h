// Many of the game's pixel shaders leave out the pixels whose alpha is below a number of the material (gAlphaRef). That number
// is mostly 0.03, also for roads and rocks of which every pixel is solid. A chip that knows that nothing will be left out can
// skip what lies behind instead, and for a shadow it needn't look at the pixels at all.
#pragma once
#include "least_alpha.h"

namespace justmtl
{
	// Whether this pixel shader, which may leave pixels out, surely leaves out none with what is set now. vertices: nullptr
	// when they aren't in the buffers that are set.
	bool IsWhole(const State& state, const Program& vertex, const Program& pixel, const VertexChoice* vertices);
} // namespace justmtl
