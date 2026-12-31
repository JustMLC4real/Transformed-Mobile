// What some drivers do wrong, and how it is done on those instead. Each way has a variable for testing: 1 takes it on
// any chip, 0 on none. They were found with DXVK, which drew before this did (android/dxvk/vk_compat.h tells where each
// comes from); those that only DXVK's own way of drawing needed are not here.
#pragma once
#include "driver.h"

namespace justvk
{
	struct Ways
	{
		// SASRT_FORGETSTATES: what is set while drawing is lost when another program is bound
		bool forgetsStates;
		// SASRT_STENCILMASK: a 0 in the program for which bits of the stencil are written counts for good
		bool stencilMask;
		// SASRT_NOMARKS: writing only stencil or depth amid steps that read that depth: the chip hangs
		bool stencilMarks;
		// SASRT_LATEFORMATS: a picture is packed only when it has one format: it gets its second when used
		bool lateFormats;
		// SASRT_NEEDSCOLOUR: a step that writes no colour goes wrong: it keeps its colours, and writes them without
		// effect
		bool needsColour;
		// SASRT_ROUGHDEPTH: the chip's rough copy of the depth is out of date when a step goes on with it: one pixel of
		// it is read before
		bool roughDepth;
		// SASRT_VERTEXWAIT: the vertices of a step go wrong while the pixels before it are still being drawn
		bool vertexWait;
		// SASRT_ENDATHOLES: a pixel that is thrown away is there all the same: its program ends instead
		bool endsAtHoles;
		// SASRT_DEPTHOFHOLES: it leaves its mark in the depth or stencil: the program writes the depth itself
		bool depthOfHoles;
		// SASRT_DIRECT=0: the window's pictures come out wrong when they are drawn to: they are copied to
		bool notDirect;
		// SASRT_OWNWINDOW: nothing right comes into Android's window: the processor puts it there (driver/own_window.h)
		bool ownWindow;
		// PowerVR, by what PPSSPP and Dolphin found (thin3d_vulkan.cpp, DriverDetails.cpp):
		// SASRT_EACHCONSTANTS: the driver writes the places of a shader's constants past the end of its list when they
		// are given while binding: each time they get a set of their own
		bool eachConstants;
		// SASRT_ONEMAKER: programs that are made at the same time spoil each other
		bool oneMaker;
		// SASRT_OWNFRAMES: what is drawn to has to be put together for the very step that it is used in
		bool ownFrames;
		// SASRT_ONETHREAD: commands that one thread writes and another sends get stuck (the emulator of Android 10):
		// the thread that draws does both
		bool oneThread;
		// SASRT_DRAWSATONCE: the thread that draws gives the driver its commands itself, rather than noting them for
		// the one that sends (notes.h)
		bool drawsAtOnce;
		// SASRT_CAREFUL: for a chip that hung although stencilMarks was taken: each step waits for all before it, and
		// all that may be left out of what a driver can do is
		bool careful;
	};

	extern Ways g_ways;

	// Whether a program can blend by a second colour of its own (D3DBLEND_SRCCOLOR2). An Adreno 740 says that it does,
	// and then refuses the programs, so only trying tells. The game asks (h_BlendsTwo in d3d9.cpp).
	enum class BlendsTwo : u32
	{
		kNo,
		kYes,
		kUnknown,
		kNoAndHung
	};

	BlendsTwo GetBlendsTwo();
	// Whether such a program is worth trying. The game doesn't need it: it draws the usual way over it.
	bool MayBlendTwo();
	void TriedBlendsTwo(VkResult result);

	void ChooseWays();
	// Once it is known what the chip can do.
	void StartBlendsTwo();

	// The graphics chip hung: noted for the next start.
	void KeepHang();
	// The driver doesn't come back from a batch: noted too, and what is taken for it is all there is.
	void KeepStuck();

	// Where what is worth keeping between two starts goes.
	std::string CacheFolder();
} // namespace justvk
