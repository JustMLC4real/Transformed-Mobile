// The device's Metal: the graphics chip, and what that can do. The files of this folder have the names that JustVK's have
// for Vulkan (host/justvk/vulkan), as Direct3D's side of it (host/justvk) is built with these too: there the namespace is
// called justmtl then (scripts/ios/build_justmtl.py).
#pragma once
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
// (Windows' headers have a type and a word that Apple's have too: they come after those, with the type under another name)
#define BOOL WindowsBool
#include <d3d9.h>
#undef BOOL
#undef interface
#include <cstdint>
#include <string>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t i32;

@class StepEncoder;

namespace justmtl
{
	struct Chip
	{
		id<MTLDevice> device;
		id<MTLCommandQueue> queue;
		bool hasPackedPc; // the PC's packed pictures; else ASTC
		bool hasBorders;  // a colour of its own around a texture; else zeroes
	};

	extern Chip g_chip;

	// ---- what Direct3D's side calls these

	typedef StepEncoder* Commands;      // to which drawing is added
	typedef id<CAMetalDrawable> Signal; // the window's picture to show when a batch is done
	typedef MTLIndexType IndexType;
	constexpr IndexType kIndex16 = MTLIndexTypeUInt16, kIndex32 = MTLIndexTypeUInt32;
	extern const char* const kRendererName;

	struct ChipFacts
	{
		const char* name;
		u32 maker, number;
		u32 largestPicture, largestVolume; // a side of it, in pixels
		float largestPoint;
	};

	ChipFacts FactsOfChip();

	// (there is no driver but the device's own)
	bool OpenDriver(void*);
	bool OpenDevice();

	void Log(const char* format, ...) __attribute__((format(printf, 1, 2)));
} // namespace justmtl
