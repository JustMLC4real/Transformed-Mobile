#include "screen.h"
#include "burst.h"
#include "copies.h"
#include "measure.h"
#include "show_times.h"
#include "ways.h"
#include <algorithm>

namespace justmtl
{
	std::atomic<u32> g_showEvery{0};
	std::atomic<bool> g_showsEachFrame{false};

	namespace
	{
		constexpr int64_t kLongestWait = 50000000; // nanoseconds, for a frame to come to the screen: three refreshes
		constexpr u32 kFramesOwn = 60; // after the back buffer was used otherwise: it may be again soon

		// Direct3D's name for the window's pictures.
		class SwapChain9 final : public Counted<IDirect3DSwapChain9>
		{
		public:
			explicit SwapChain9(Device9& device) : m_device(device) {}

			HRESULT Present(const RECT* from, const RECT* to, HWND window, const RGNDATA* changed, DWORD) override
			{
				return m_device.Present(from, to, window, changed);
			}

			HRESULT GetFrontBufferData(IDirect3DSurface9*) override { return Refuse("GetFrontBufferData"); }

			HRESULT GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface9** out) override
			{
				return m_device.GetBackBuffer(0, index, type, out);
			}

			HRESULT GetRasterStatus(D3DRASTER_STATUS*) override { return Refuse("GetRasterStatus"); }

			HRESULT GetDisplayMode(D3DDISPLAYMODE* out) override { return m_device.GetDisplayMode(0, out); }

			HRESULT GetDevice(IDirect3DDevice9** out) override { return Give(&m_device, out); }

			HRESULT GetPresentParameters(D3DPRESENT_PARAMETERS* out) override
			{
				*out = m_device.Parameters();
				return D3D_OK;
			}

		private:
			Device9& m_device;
		};
	} // namespace

	Screen::Screen(Device9& device, HWND window)
		: m_device(device), m_handle(window), m_swapChain(new SwapChain9(device))
	{
		if (CAMetalLayer* const layer = Layer())
		{
			layer.device = g_chip.device;
			layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
			layer.framebufferOnly = NO; // (it is copied to at times)
			layer.maximumDrawableCount = 3;
			layer.opaque = YES;
			Log("the window: %.0fx%.0f", layer.drawableSize.width, layer.drawableSize.height);
		}
	}

	void Screen::SetPicture(Surface9& picture)
	{
		if (m_picture)
		{
			m_picture->Store().ShowInstead(nullptr);
		}
		m_picture.Set(&picture);
		m_isBegun = m_isDirect = false;
	}

	// (the handle is the address where the app keeps it)
	CAMetalLayer* Screen::Layer() const
	{
		return m_handle ? LayerOf(*reinterpret_cast<ANativeWindow**>(m_handle)) : nil;
	}

	bool Screen::Acquire()
	{
		if (m_drawable)
		{
			return true;
		}
		const u64 start = Nanoseconds();
		if (m_isBeforeShown)
		{
			dispatch_semaphore_wait(m_isBeforeShown, dispatch_time(DISPATCH_TIME_NOW, kLongestWait));
			m_isBeforeShown = nil;
		}
		@autoreleasepool
		{
			m_drawable = [Layer() nextDrawable];
		}
		if (show_times::IsWanted())
		{
			show_times::Add(show_times::Wait::kPicture, Nanoseconds() - start);
		}
		if (!m_drawable) // (none came for a second)
		{
			return false;
		}
		id<MTLTexture> const texture = m_drawable.texture;
		m_window = std::make_unique<Picture>(
			FormatOf(D3DFMT_X8R8G8B8), texture, Extent{u32(texture.width), u32(texture.height), 1});
		return true;
	}

	// ---- a frame

	void Screen::BeforeDrawing(bool isSrgb)
	{
		if (m_isBegun)
		{
			return;
		}
		m_isBegun = true;
		// (the window's pictures have no second format to make linear values fit for the screen)
		if (g_ways.notDirect || m_framesOwn || m_isHidden || isSrgb || !Layer())
		{
			return;
		}
		// What was drawn before this doesn't have to wait for the window.
		m_device.Submit();
		const Extent size = m_picture->GetExtent();
		if (!Acquire() || m_window->GetExtent().width != size.width || m_window->GetExtent().height != size.height)
		{
			return;
		}
		m_window->hasContent = false;
		m_picture->Store().ShowInstead(m_window.get());
		m_isDirect = true;
		static bool isTold;
		if (!isTold)
		{
			isTold = true;
			Log("drawing straight into the window's pictures");
		}
	}

	bool Screen::CanUse(const Surface9* surface)
	{
		if (surface != m_picture.Get())
		{
			return true;
		}
		m_framesOwn = kFramesOwn;
		return !m_isDirect;
	}

	void Screen::Present()
	{
		Painter& painter = m_device.GetPainter();
		painter.ClearNow(*m_window);
		painter.EndPass();
		if (burst::IsWanted())
		{
			m_device.Submit();
			burst::Look(*m_window);
		}
		m_picture->Store().ShowInstead(nullptr);
		m_window.reset(); // (the painter forgets it by that)
		// Of two frames that wait for the screen iOS sometimes shows only the last. So the next one waits for this. (With two
		// pictures instead of three in the window nextDrawable did that, but at some starts it took a second.) Not in a race:
		// there the chip draws one frame while the next is made.
		if (g_showsEachFrame)
		{
			dispatch_semaphore_t const isShown = m_isBeforeShown = dispatch_semaphore_create(0);
			[m_drawable addPresentedHandler:^(id<MTLDrawable>) { dispatch_semaphore_signal(isShown); }];
		}
		m_device.Submit(m_drawable);
		m_drawable = nil;
		m_lastShown = Nanoseconds();
	}

	void Screen::Show(u64 framesAhead)
	{
		if (m_isDirect)
		{
			Present();
		}
		else if (m_isBegun && !m_isHidden && Acquire())
		{
			const Extent from = m_picture->GetExtent(), to = m_window->GetExtent();
			CopyPart(*m_picture->GetPicture(), {0, 0, {0, 0, LONG(from.width), LONG(from.height)}}, *m_window,
				{0, 0, {0, 0, LONG(to.width), LONG(to.height)}}, true);
			Present();
		}
		else
		{
			m_device.Submit();
		}
		m_isBegun = m_isDirect = false;
		m_framesOwn -= m_framesOwn > 0;

		m_frames.push_back(g_work.Now() - 1);
		if (m_frames.size() > framesAhead)
		{
			const u64 start = Nanoseconds();
			g_work.Wait(m_frames.front());
			if (show_times::IsWanted())
			{
				show_times::Add(show_times::Wait::kChip, Nanoseconds() - start);
			}
			m_frames.pop_front();
		}
		const u64 kMillisecond = 1000000;
		m_isHidden = g_showEvery && Nanoseconds() - m_lastShown < g_showEvery * kMillisecond;
	}
} // namespace justmtl

extern "C" __attribute__((visibility("default"))) void SasrtShowEachFrame(bool isWanted)
{
	justmtl::g_showsEachFrame = isWanted;
}
