#pragma once
#include <d3d9.h>

namespace d3d9
{
	// Starts what draws. nullptr: there is none, or no video chip that it can use.
	IDirect3D9* OpenDirect3D();

	// Whether the graphics chip hangs on marks in the stencil while the depth beside them is read. The game does
	// without them then.
	bool HangsOnMarks();
} // namespace d3d9
