// The app's window: its pictures, and showing them. As JustVK's does (host/justvk/vulkan/screen.h), the game draws its frame
// straight into the window's next picture when it can be done; else it has one of its own, which is copied.
#pragma once
#include "device9.h"
#include "window.h"
#include <deque>

namespace justmtl
{
	class Screen
	{
	public:
		Screen(Device9& device, HWND window);

		// What the game calls its back buffer.
		void SetPicture(Surface9& picture);

		Surface9* GetPicture() const { return m_picture.Get(); }

		// It is going to be drawn to: the first time in a frame it becomes the window's own picture. isSrgb: with linear values.
		void BeforeDrawing(bool isSrgb);
		// It is used otherwise than to draw to: the next frames are in one of its own. False: it can't be done in this frame,
		// which is in the window's picture already.
		bool CanUse(const Surface9* surface);

		Signal TakeWait() { return nil; }

		// The frame is done. framesAhead: how many the chip may still have to do.
		void Show(u64 framesAhead);

		IDirect3DSwapChain9* GetSwapChain() { return m_swapChain.Get(); }

	private:
		CAMetalLayer* Layer() const;
		bool Acquire();
		void Present();

		Device9& m_device;
		const HWND m_handle;
		Held<Counted<IDirect3DSwapChain9>> m_swapChain;
		Held<Surface9> m_picture;

		id<CAMetalDrawable> m_drawable; // ours until it is shown
		std::unique_ptr<Picture> m_window; // its picture
		bool m_isBegun = false;            // something was drawn in this frame
		bool m_isDirect = false;           // and it went into the window's picture
		u32 m_framesOwn = 0;               // still to come that aren't drawn straight into the window
		bool m_isHidden = false;
		dispatch_semaphore_t m_isBeforeShown = nil; // the frame before came to the screen; nil: that isn't waited for
		u64 m_lastShown = 0;      // nanoseconds
		std::deque<u64> m_frames; // their batches
	};

	// The device test draws without showing: a frame is shown only so many milliseconds after the one before. 0: all are.
	extern std::atomic<u32> g_showEvery;
	// None may be left out for a later one, as in a movie.
	extern std::atomic<bool> g_showsEachFrame;
} // namespace justmtl
