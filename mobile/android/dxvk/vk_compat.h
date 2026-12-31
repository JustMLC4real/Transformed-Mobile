// Vulkan features that DXVK requires but many Android drivers lack, done with what every driver of Vulkan 1.3 has.
// DXVK's own sources call this; scripts/android/build_dxvk.py builds it into DXVK.
#pragma once
#include "vulkan/vulkan.h"

namespace dxvk::vkcompat
{
	// What the driver lacks. Set when the adapter is checked, before the device is made (dxvk_device_info.cpp).
	struct Missing
	{
		bool maintenance5 = false;   // VK_KHR_maintenance5
		bool maintenance6 = false;   // VK_KHR_maintenance6
		bool loadOpNone = false;     // VK_KHR_load_store_op_none
		bool nullDescriptor = false; // of VK_EXT_robustness2: leaving a slot of a shader empty
		bool depthClip = false;      // VK_EXT_depth_clip_enable: done in DXVK's own sources (dxvk_graphics.cpp)
		bool depthClamp = false;     // depth past the near and far plane: always cut off, as the game always asks
		bool samplerTable = false;   // of descriptorIndexing: writing DXVK's table of samplers while it is in use
		bool strideAtDraw = false; // the distance between vertices given while drawing: some Mali drivers read it wrong
		bool overlap = false;      // the vertices of a step while the pixels of the step before are being drawn
		bool careful = false;      // all that a driver may trip over (chooseWays)
		bool forgetsStates = false;   // what is set while drawing: lost when another program is bound
		bool needsColour = false;     // a step that writes no colour goes wrong: it writes its colours without effect
		bool oneQueue = false;        // copying goes wrong in a queue of its own: it goes where the drawing goes
		bool phoneWay = false;        // what DXVK does for the chips of phones goes wrong: drawsPlainly
		bool presentTimes = false;    // asking when a frame was shown goes wrong: it isn't asked
		bool roughDepth = false;      // the chip's rough copy of the depth is out of date when a step goes on with it
		bool stencilMask = false;     // which bits of the stencil are written: a 0 in the program counts for good
		bool lateFormats = false;     // a picture is packed only when it has one format: it gets its second when used
		bool stencilMarks = false;    // writing only stencil or depth amid steps that read that depth: the chip hangs
		bool endsAtHoles = false;     // a pixel that is thrown away is there all the same: its program ends instead
		bool depthOfHoles = false;    // it leaves its mark in the depth or stencil: the program writes the depth itself
		bool samplerSlots = false;    // it refuses programs that look a sampler up: as when samplerTable is missing
		bool ownWindow = false;       // nothing right comes into Android's window: the processor puts it there
		bool int64 = false;           // whole numbers of 64 bits in shaders: nothing the game uses needs them
		uint32_t hostMemoryTypes = 0; // a bit for each kind of memory that the processor can write to
		uint32_t cachedMemoryTypes = 0; // those of them that it reads fast
		uint32_t graphicsFamily = 0;  // of the queue that draws
	};

	extern Missing g_missing;

	// Whether a program can blend by a second colour of its own (D3DBLEND_SRCCOLOR2). An Adreno 740 says that it does,
	// and then refuses the programs, so only trying tells. The game asks (SasrtBlendsTwo): it draws its light in one
	// step without that when it can't be done, and in the original's four over it as long as that isn't known. Such a
	// chip that hangs gets those four from the next start on.
	enum class BlendsTwo : uint32_t
	{
		no,
		yes,
		unknown,
		noAndHung
	};

	// Notes which driver this is and decides how it is drawn on, before DXVK picks what it uses of the chip. Each way
	// has a variable for testing: 1 takes it on any chip, 0 on none. None of them was tried on such a phone itself.
	//
	// oneQueue, SASRT_ONEQUEUE: every chip. Others saw what was copied in a second queue arrive as zeros, and a hang
	// after it (https://github.com/GameNative/mesa/commit/4553885b52). An Adreno 750 hung at the game's first copies.
	//
	// phoneWay, SASRT_PLAIN: Adreno 840 from 512.842, where the time that the processor needs for a frame kept growing
	// on a player's phone (perhaps https://github.com/doitsujin/dxvk/issues/5899). Not PowerVR, which read the wrong
	// pixels for others (https://github.com/GameNative/mesa/commit/0205dd116a): the game runs well on a player's
	// BXM-8-256. And malisx2, a driver that a player can choose: it skips a second list of commands, so all stayed
	// black.
	//
	// presentTimes, SASRT_PRESENTTIMES: Qualcomm. Two Samsungs that have VK_EXT_present_timing (Adreno 830 and 840)
	// took more and more of the processor's time for each frame, up to 46 ms after five minutes, until the game was
	// started again; in the device test, which shows few frames, they didn't, and nor does another Adreno 830 without
	// it. So this is more likely what makes that grow than phoneWay. A Mali-G720 has it too and runs well.
	//
	// roughDepth, SASRT_ROUGHDEPTH: Adreno 8xx. Reading one pixel of the depth before the step makes it right, as
	// others measured (https://github.com/igawa6/peanuts-native/pull/2040).
	//
	// forgetsStates, SASRT_FORGETSTATES: Qualcomm before 512.800 and Arm before 44.1 (its erratum 3809538).
	//
	// stencilMask, SASRT_STENCILMASK: Arm before 43, as in ANGLE's useNonZeroStencilWriteMaskStaticState.
	//
	// lateFormats, SASRT_LATEFORMATS: Mali before Valhall, such as the G52, by Arm's guide to its compression (AFBC).
	// And Adreno 740: on a player's phone the graphics chip was done in an eighth less time.
	//
	// stencilMarks, SASRT_NOMARKS: Adreno 61x, and any chip that hung on the plain way. A player's Adreno 619
	// (512.762.43) hung each time at the first lamps of a scene, also when careful, and without their marks at the
	// first water. The game leaves such steps out there (guest/src/scene/SlSceneUnseenSteps.cpp).
	//
	// endsAtHoles, SASRT_ENDATHOLES: Mesa's Zink says that PowerVR's driver gets demoting pixels wrong. depthOfHoles,
	// SASRT_DEPTHOFHOLES: Mali, and Adreno 6xx to 8xx, in PPSSPP (Common/GPU/Vulkan/thin3d_vulkan.cpp), which does the
	// same about it. The game may not have what it goes wrong at, so only the chip test takes these.
	//
	// samplerSlots, SASRT_SAMPLERSLOTS: PowerVR BXM-4-64, for which Imagination's own translator (2026 R3) refuses all
	// programs that look a sampler up in the table (dev/android/translators.py); for a BXM-8-256 it takes them.
	//
	// ownWindow, SASRT_OWNWINDOW: PanVK 27.0.0 can't take the memory of a window's pictures
	// (https://github.com/zenithblue-oss/panvk-kbase-android/issues/91). Only the chip test takes it, too, when it saw
	// that nothing comes on the screen.
	//
	// Careful is for a chip that hung although it was drawn on the plain way, and from the first start for an
	// Adreno 740 with a driver before 512.676.69: each step waits for all before it, depth is kept as D32 instead of
	// D24, copying has no queue of its own, no step goes without writing colour, and what FEWFEATURES=1 leaves out is
	// not used. For testing: SASRT_CAREFUL=1 on any chip, 0 on none.
	//
	// Others measured on an Adreno 740 with 512.676 that a draw which writes no colour reads wrong values
	// (https://github.com/igawa6/peanuts-native/pull/850), and that the side to leave out is lost when a program is
	// bound (https://github.com/igawa6/peanuts-native/pull/845).
	void chooseWays(const VkPhysicalDeviceProperties& chip, VkDriverId driver);

	// What the driver says about it at the start, and what an earlier start found out.
	void startBlendsTwo(bool isSupported);

	// Such a program has been made, or was refused. The latter is kept for the next starts, until the driver is
	// another.
	void triedBlendsTwo(VkResult result);

	// For testing: SASRT_REFUSE=1 refuses those programs, as that chip does; 2 leaves it unknown.
	bool refusesTwo();

	// The graphics chip hung: the next start notes what it is given to draw, so that its log tells where it hangs
	// (dxvk_hang.cpp). For testing: SASRT_HANG=<seconds> looks at once, and calls the work of that moment a hang.
	void keepHang();
	bool startLookingForHang();
	bool isHangAsked();

	// From then on, until the driver is another, DXVK draws as it does on a PC. What it does for the chips of phones
	// (a second list of commands for each step, only the part of the picture that is drawn to) may be what it hung on.
	// A driver of phoneWay is drawn on like that from the first start.
	// When it hangs even so, the next starts are careful (chooseWays).
	bool drawsPlainly();

	// What an empty texture slot of this kind holds: a black picture, or nothing when the driver takes an empty slot.
	VkDescriptorImageInfo nullImage(VkImageViewType type);

	// The function that DXVK gets for a name: the driver's own, or one from here that stands in for it.
	PFN_vkVoidFunction deviceProc(VkDevice device, PFN_vkGetDeviceProcAddr get, const char* name);
} // namespace dxvk::vkcompat
