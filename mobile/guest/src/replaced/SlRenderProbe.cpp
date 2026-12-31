// Replaces the game's SlRenderProbe.cpp, a tool that measures Direct3D's calls by changing x86 code: it does nothing
// here.
#include "SlRender/PcDx9/SlRenderProbe.h"

void SlRenderProbe_Attach(IDirect3DDevice9*) {}

void SlRenderProbe_FrameStart(unsigned int) {}

void SlRenderProbe_Lock(IDirect3DResource9*, unsigned int, unsigned int) {}

void SlRenderProbe_FrameEnd() {}

void SlRenderProbe_DeviceReset() {}

void SlRenderProbe_Close() {}
