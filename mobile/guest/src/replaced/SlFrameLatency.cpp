// Replaces the game's SlFrameLatency.cpp, which holds a frame until the graphics chip can take it, so that the player's
// controls are read late: it does nothing here, as the port has a wait of its own.
#include "SlRender/PcDx9/SlFrameLatency.h"

__int64 SlFrameLatency_BuildAt(__int64 now, __int64)
{
	return now;
}

void* SlFrameLatency_Event()
{
	return 0;
}

void SlFrameLatency_BeginFrame(__int64) {}

void SlFrameLatency_EndFrame() {}

void SlFrameLatency_BeforePresent(IDirect3DDevice9*) {}

void SlFrameLatency_AfterPresent() {}
