#pragma once
#include "painter.h"
#include <vector>

namespace chip
{
	struct Probe
	{
		const char* name;
		int (*paint)(Painter& painter); // how much of it is wrong; below 0: it could not be painted
		bool hasMarks = false;          // in the stencil, which the game can do without (d3d9::HangsOnMarks)
	};

	const std::vector<Probe>& Probes();
	const DWORD* InstanceProgram();
	const DWORD* SkinProgram();
} // namespace chip
