// The app's window: its pictures, and showing them.
//
// When it can be done the game draws its frame straight into the window's next picture, so that nothing has to be
// copied to it at the end: on a phone that would be a whole step over the full screen. That goes when the window is as
// large as the game's picture and the game does nothing with it but draw to it. Else the game has a picture of its own,
// which is copied.
#pragma once
#include "device9.h"
#include <deque>

struct ANativeWindow;

namespace justvk
{
	class Screen
	{
	public:
		Screen(Device9& device, HWND window);

		// What the game calls its back buffer.
		void SetPicture(Surface9& picture);

		Surface9* GetPicture() const { return m_picture.Get(); }

		// It is going to be drawn to: the first time in a frame it becomes the window's own picture. isSrgb: with
		// linear values.
		void BeforeDrawing(bool isSrgb);
		// It is used otherwise than to draw to: the next frames are in one of its own. False: it can't be done in this
		// frame, which is in the window's picture already.
		bool CanUse(const Surface9* surface);

		// What the batch that is sent off next has to wait for: the first that draws into the window's picture. Null:
		// nothing.
		VkSemaphore TakeWait();

		// The frame is done. framesAhead: how many the chip may still have to do.
		void Show(u64 framesAhead);

		IDirect3DSwapChain9* GetSwapChain() { return m_swapChain.Get(); }

	private:
		struct Image
		{
			std::unique_ptr<Picture> picture;
			VkSemaphore isDrawn;
		};

		struct Turn
		{
			VkSemaphore hasImage;
			u64 batch; // that waited for it
		};

		ANativeWindow* Window() const;
		bool Open();
		void Close(bool isWindowGone);
		bool Acquire();
		void CopyToWindow();
		void Present();

		Device9& m_device;
		const HWND m_handle;
		Held<Counted<IDirect3DSwapChain9>> m_swapChain;
		Held<Surface9> m_picture;

		ANativeWindow* m_window = nullptr; // for which there is a surface
		VkSurfaceKHR m_surface = VK_NULL_HANDLE;
		VkSwapchainKHR m_chain = VK_NULL_HANDLE;
		Extent m_size = {};
		std::vector<Image> m_images;
		std::deque<Turn> m_turns; // the longest ago first
		u32 m_image = 0;
		VkSemaphore m_hasImage = VK_NULL_HANDLE;
		bool m_isAcquired = false; // m_image is ours until it is shown
		bool m_isBegun = false;    // something was drawn in this frame
		bool m_isDirect = false;   // and it went into the window's picture
		u32 m_framesOwn = 0;       // still to come that aren't drawn straight into the window
		bool m_isHidden = false;
		u64 m_lastShown = 0;      // nanoseconds
		std::deque<u64> m_frames; // their batches
	};

	// The device test draws without showing: a frame is shown only so many milliseconds after the one before. 0: all
	// are.
	extern std::atomic<u32> g_showEvery;
} // namespace justvk
