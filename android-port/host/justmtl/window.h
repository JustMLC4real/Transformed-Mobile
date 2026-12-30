// The app's window: a layer of Metal.
#pragma once
#include "driver.h"

struct ANativeWindow; // (a CAMetalLayer is behind it)

namespace justmtl
{
	struct WindowSize
	{
		u32 width, height;
	};

	inline CAMetalLayer* LayerOf(ANativeWindow* window)
	{
		return (__bridge CAMetalLayer*)reinterpret_cast<void*>(window);
	}

	inline WindowSize SizeOf(ANativeWindow* window)
	{
		const CGSize size = LayerOf(window).drawableSize;
		return {u32(size.width), u32(size.height)};
	}
} // namespace justmtl
