// Whether a pixel shader looks at a picture only in the place of the pixel that it is for, as the light does with the depth.
#pragma once
#include "justvk/shader/bytecode.h"

namespace justmtl
{
	// The samplers that are only read with a texture coordinate just as it comes from the vertices, a bit for each. Anything
	// that isn't plainly so is left out.
	uint16_t StraightSamplers(const shader::Program& program);
} // namespace justmtl
