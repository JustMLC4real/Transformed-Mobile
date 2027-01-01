#pragma once

// Not in the original game: the values of the <lowlatency> setting (SlFrameLatency.h).
struct IDirect3DDevice9;

enum SlLatencySetting
{
	kSlLatency_Off,
	kSlLatency_Game,    // the game's own, from when the GPU finishes its frames
	kSlLatency_Driver,  // the driver's, or the game's own where the driver has none
	kSlLatency_Count
};

// The drivers' own waits are not in this version.
inline void SlLatency_Choose(unsigned int) {}
inline bool SlLatency_IsDriver() { return false; }
inline void SlLatency_RequestFrame(unsigned __int64, void (*)(unsigned __int64)) {}
inline void SlLatency_BeginBuild(unsigned __int64) {}
inline void SlLatency_EndBuild(unsigned __int64) {}
inline void SlLatency_BeginRender(IDirect3DDevice9*, unsigned __int64) {}
inline void SlLatency_BeforePresent(IDirect3DDevice9*, unsigned __int64, void (*)(unsigned __int64)) {}
