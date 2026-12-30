#include "screen.h"
#include "measure.h"
#include "ways.h"
#include "driver/own_window.h"
#include <algorithm>
#include <android/native_window.h>
#include <cstdlib>
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan_android.h>

namespace justvk
{
	std::atomic<u32> g_showEvery{0};

	namespace
	{
		constexpr u32 kFramesOwn = 60; // after the back buffer was used otherwise: it may be again soon

		VkSemaphore MakeSemaphore()
		{
			const VkSemaphoreCreateInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
			VkSemaphore semaphore = VK_NULL_HANDLE;
			Check(vk.CreateSemaphore(g_chip.device, &info, nullptr, &semaphore), "vkCreateSemaphore");
			return semaphore;
		}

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

	// (the handle is the address where the app keeps it: Android makes another one each time the app comes back)
	ANativeWindow* Screen::Window() const
	{
		return m_handle ? *reinterpret_cast<ANativeWindow**>(m_handle) : nullptr;
	}

	// ---- the window's pictures

	bool Screen::Open()
	{
		ANativeWindow* const window = Window();
		if (window != m_window)
		{
			Close(true);
			m_window = window;
		}
		if (!window || m_chain)
		{
			return window;
		}
		if (!m_surface)
		{
			PFN_vkCreateAndroidSurfaceKHR create = reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(
				vk.GetInstanceProcAddr(g_chip.instance, "vkCreateAndroidSurfaceKHR"));
			VkAndroidSurfaceCreateInfoKHR info = {VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
			info.window = g_ways.ownWindow ? driver::UnseenWindow(window) : window;
			if (!create || !Check(create(g_chip.instance, &info, nullptr, &m_surface), "vkCreateAndroidSurfaceKHR"))
			{
				return false;
			}
			VkBool32 canShow = VK_FALSE;
			vk.GetPhysicalDeviceSurfaceSupportKHR(g_chip.physical, g_chip.family, m_surface, &canShow);
			if (!canShow)
			{
				Log("NOT AVAILABLE: showing pictures from the queue that draws");
			}
		}
		VkSurfaceCapabilitiesKHR surface;
		if (!Check(vk.GetPhysicalDeviceSurfaceCapabilitiesKHR(g_chip.physical, m_surface, &surface),
				"vkGetPhysicalDeviceSurfaceCapabilitiesKHR"))
		{
			Close(true);
			return false;
		}
		VkSwapchainCreateInfoKHR info = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
		info.surface = m_surface;
		info.minImageCount = std::max(surface.minImageCount + 1, 3u);
		if (surface.maxImageCount)
		{
			info.minImageCount = std::min(info.minImageCount, surface.maxImageCount);
		}
		info.imageExtent = surface.currentExtent;
		info.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
		if (info.imageExtent.height > info.imageExtent.width &&
			surface.supportedTransforms & VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR)
		{
			// A large screen that stands upright: the picture lies on its side, and Android turns it by a quarter.
			std::swap(info.imageExtent.width, info.imageExtent.height);
			info.preTransform = VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
		}
		// (every Android has this one, and it stays one format: some drivers pack it wrongly with a second)
		const Format& format = FormatOf(D3DFMT_X8B8G8R8);
		info.imageFormat = format.plain;
		info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
		info.imageArrayLayers = 1;
		info.imageUsage =
			VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (surface.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT);
		info.compositeAlpha = surface.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
								  ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
								  : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
		info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
		if (m_device.Parameters().PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE)
		{
			u32 count = 0;
			vk.GetPhysicalDeviceSurfacePresentModesKHR(g_chip.physical, m_surface, &count, nullptr);
			std::vector<VkPresentModeKHR> modes(count);
			vk.GetPhysicalDeviceSurfacePresentModesKHR(g_chip.physical, m_surface, &count, modes.data());
			for (const VkPresentModeKHR mode : {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR})
			{
				if (std::find(modes.begin(), modes.end(), mode) != modes.end())
				{
					info.presentMode = mode;
				}
			}
		}
		info.clipped = VK_TRUE;
		if (!Check(vk.CreateSwapchainKHR(g_chip.device, &info, nullptr, &m_chain), "vkCreateSwapchainKHR"))
		{
			m_chain = VK_NULL_HANDLE;
			Close(true);
			return false;
		}
		m_size = {info.imageExtent.width, info.imageExtent.height, 1};
		u32 count = 0;
		vk.GetSwapchainImagesKHR(g_chip.device, m_chain, &count, nullptr);
		std::vector<VkImage> images(count);
		vk.GetSwapchainImagesKHR(g_chip.device, m_chain, &count, images.data());
		for (const VkImage image : images)
		{
			m_images.push_back({std::make_unique<Picture>(format, image, m_size), MakeSemaphore()});
		}
		Log("the window: %ux%u, %u pictures, way %d%s", m_size.width, m_size.height, count, int(info.presentMode),
			info.preTransform == VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR ? "" : ", turned");
		return true;
	}

	void Screen::Close(bool isWindowGone)
	{
		m_picture->Store().ShowInstead(nullptr);
		m_isDirect = m_isAcquired = false;
		if (m_chain)
		{
			for (Image& image : m_images)
			{
				image.picture.reset();
			}
			m_device.Submit();
			g_work.WaitUntilSent();
			vk.DeviceWaitIdle(g_chip.device);
			m_device.WaitFor(g_work.Now() - 1);
			for (const Image& image : m_images)
			{
				vk.DestroySemaphore(g_chip.device, image.isDrawn, nullptr);
			}
			m_images.clear();
			vk.DestroySwapchainKHR(g_chip.device, m_chain, nullptr);
			m_chain = VK_NULL_HANDLE;
		}
		if (isWindowGone && m_surface)
		{
			vk.DestroySurfaceKHR(g_chip.instance, m_surface, nullptr);
			m_surface = VK_NULL_HANDLE;
		}
	}

	bool Screen::Acquire()
	{
		if (m_isAcquired)
		{
			return true;
		}
		// (the last picture has to be on its way first: Vulkan doesn't take the two at the same time)
		const VkResult shown = g_work.WaitUntilShown();
		if (shown != VK_SUCCESS && shown != VK_SUBOPTIMAL_KHR)
		{
			Log("showing a picture: %d", int(shown));
			Close(shown != VK_ERROR_OUT_OF_DATE_KHR);
		}
		for (int attempt = 0; attempt < 2 && Open(); ++attempt)
		{
			if (!m_turns.empty() && g_work.IsDone(m_turns.front().batch))
			{
				m_hasImage = m_turns.front().hasImage;
				m_turns.pop_front();
			}
			else
			{
				m_hasImage = MakeSemaphore();
			}
			const VkResult result =
				vk.AcquireNextImageKHR(g_chip.device, m_chain, UINT64_MAX, m_hasImage, VK_NULL_HANDLE, &m_image);
			if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) // (the latter as long as the phone stands upright)
			{
				m_isAcquired = true;
				return true;
			}
			vk.DestroySemaphore(g_chip.device, std::exchange(m_hasImage, VK_NULL_HANDLE), nullptr);
			// The app was away and has a new window, or it has another size.
			Log("the window's next picture: %d", int(result));
			Close(result != VK_ERROR_OUT_OF_DATE_KHR);
		}
		return false;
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
		if (g_ways.notDirect || m_framesOwn || m_isHidden || isSrgb || !Window())
		{
			return;
		}
		// What was drawn before this doesn't have to wait for the window.
		m_device.Submit();
		const Extent size = m_picture->GetExtent();
		if (!Acquire() || m_size.width != size.width || m_size.height != size.height)
		{
			return;
		}
		Picture& picture = *m_images[m_image].picture;
		picture.use = Use::kNew;
		m_picture->Store().ShowInstead(&picture);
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

	VkSemaphore Screen::TakeWait()
	{
		const VkSemaphore semaphore = std::exchange(m_hasImage, VK_NULL_HANDLE);
		if (semaphore)
		{
			m_turns.push_back({semaphore, g_work.Now()});
		}
		return semaphore;
	}

	void Screen::CopyToWindow()
	{
		Picture& to = *m_images[m_image].picture;
		to.use = Use::kNew;
		Picture& from = *m_picture->GetPicture();
		const Extent size = m_picture->GetExtent();
		m_device.CommandsToCopy(from, Use::kCopyFrom);
		const VkCommandBuffer commands = m_device.CommandsToCopy(to, Use::kCopyTo);
		VkImageBlit blit = {};
		blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		blit.srcOffsets[1] = {i32(size.width), i32(size.height), 1};
		blit.dstOffsets[1] = {i32(m_size.width), i32(m_size.height), 1};
		const bool isSameSize = size.width == m_size.width && size.height == m_size.height;
		vk.CmdBlitImage(commands, from.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.Image(),
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, isSameSize ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
	}

	void Screen::Present()
	{
		Image& image = m_images[m_image];
		m_device.GetPainter().ClearNow(*image.picture);
		m_device.GetPainter().EndPass();
		Barriers barriers;
		barriers.Add(*image.picture, Use::kShow);
		barriers.Record(g_work.Commands());
		m_device.GetPainter().Forget(*image.picture);
		m_picture->Store().ShowInstead(nullptr);
		m_device.Submit(image.isDrawn);
		m_isAcquired = false;

		g_work.Show(m_chain, m_image, image.isDrawn);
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
			CopyToWindow();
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
			g_work.Wait(m_frames.front());
			m_frames.pop_front();
		}
		const u64 kMillisecond = 1000000;
		m_isHidden = g_showEvery && Nanoseconds() - m_lastShown < g_showEvery * kMillisecond;
	}
} // namespace justvk
