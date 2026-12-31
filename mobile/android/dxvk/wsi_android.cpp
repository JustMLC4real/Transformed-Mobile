// DXVK's window system layer for Android; scripts/android/build_dxvk.py builds it into DXVK, which picks it by
// DXVK_WSI_ANDROID.
//
// A window handle is the address where the app keeps its ANativeWindow, and not that window itself: Android makes
// another one each time the app comes back to the front. There is one monitor, and the game always fills it.
#define VK_USE_PLATFORM_ANDROID_KHR 1
#include <android/native_window.h>
#include "wsi/wsi_platform.h"
#include "wsi/wsi_monitor.h"
#include "wsi/wsi_edid.h"
#include "driver/own_window.h"
#include "vk_compat.h"
#include <vulkan/vulkan_android.h>
#include <cstring>
#include <utility>

namespace dxvk::wsi
{
	namespace
	{
		struct Size
		{
			uint32_t width, height;
		};

		// What the game gets to choose from. The last is the screen, as far as the game knows: the real one's size
		// comes from the window.
		constexpr Size kModes[] = {{640, 480}, {800, 600}, {960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}};
		constexpr uint32_t kModeCount = sizeof(kModes) / sizeof(kModes[0]);
		constexpr Size kScreen = kModes[kModeCount - 1];
		constexpr uint32_t kRefreshRate = 60;

		// Any number will do, as long as it isn't 0.
		HMONITOR TheMonitor()
		{
			return reinterpret_cast<HMONITOR>(intptr_t(1));
		}

		ANativeWindow* WindowOf(HWND handle)
		{
			return *reinterpret_cast<ANativeWindow**>(handle);
		}

		bool Describe(Size size, WsiMode* mode)
		{
			mode->width = size.width;
			mode->height = size.height;
			mode->refreshRate = WsiRational{kRefreshRate * 1000, 1000};
			mode->bitsPerPixel = 32;
			mode->interlaced = false;
			return true;
		}
	} // namespace

	std::optional<WsiDisplayMetadata> parseColorimetryInfo(const WsiEdidData&)
	{
		return std::nullopt;
	}

	class AndroidWsiDriver final : public WsiDriver
	{
	public:
		std::vector<const char*> getInstanceExtensions() override
		{
			return {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
		}

		// ---- the monitor

		HMONITOR getDefaultMonitor() override { return TheMonitor(); }

		HMONITOR enumMonitors(uint32_t index) override { return index == 0 ? TheMonitor() : nullptr; }

		HMONITOR enumMonitors(const LUID**, uint32_t, uint32_t index) override { return enumMonitors(index); }

		HMONITOR getWindowMonitor(HWND) override { return TheMonitor(); }

		bool getDisplayName(HMONITOR, WCHAR (&name)[32]) override
		{
			const char text[] = "\\\\.\\DISPLAY1"; // as Windows calls the first one
			std::memset(name, 0, sizeof(name));
			for (size_t i = 0; i < sizeof(text); i++)
			{
				name[i] = WCHAR(text[i]);
			}
			return true;
		}

		WsiEdidData getMonitorEdid(HMONITOR) override { return {}; }

		bool getDesktopCoordinates(HMONITOR, RECT* rect) override
		{
			*rect = RECT{0, 0, LONG(kScreen.width), LONG(kScreen.height)};
			return true;
		}

		bool getDisplayMode(HMONITOR, uint32_t index, WsiMode* mode) override
		{
			return index < kModeCount && Describe(kModes[index], mode);
		}

		bool getCurrentDisplayMode(HMONITOR, WsiMode* mode) override { return Describe(kScreen, mode); }

		bool getDesktopDisplayMode(HMONITOR, WsiMode* mode) override { return Describe(kScreen, mode); }

		bool restoreDisplayMode() override { return true; }

		// ---- the window

		bool isWindow(HWND handle) override { return handle != nullptr; }

		bool isMinimized(HWND) override { return false; }

		bool isOccluded(HWND) override { return false; }

		void getWindowSize(HWND handle, uint32_t* width, uint32_t* height) override
		{
			ANativeWindow* const window = handle ? WindowOf(handle) : nullptr;
			if (width)
			{
				*width = window ? uint32_t(ANativeWindow_getWidth(window)) : kScreen.width;
			}
			if (height)
			{
				*height = window ? uint32_t(ANativeWindow_getHeight(window)) : kScreen.height;
			}
			if (width && height && *height > *width)
			{
				std::swap(*width, *height); // the picture lies on its side on an upright screen (dxvk_presenter.cpp)
			}
		}

		// The app's window always has the size of the screen, so there is nothing to be changed or kept.

		void resizeWindow(HWND, DxvkWindowState*, uint32_t, uint32_t) override {}

		void saveWindowState(HWND, DxvkWindowState*, bool) override {}

		void restoreWindowState(HWND, DxvkWindowState*, bool) override {}

		bool setWindowMode(HMONITOR, HWND, DxvkWindowState*, const WsiMode&) override { return true; }

		bool enterFullscreenMode(HMONITOR, HWND, DxvkWindowState*, bool) override { return true; }

		bool leaveFullscreenMode(HWND, DxvkWindowState*) override { return true; }

		void updateFullscreenWindow(HMONITOR, HWND, bool) override {}

		VkResult createSurface(
			HWND handle, PFN_vkGetInstanceProcAddr get, VkInstance instance, VkSurfaceKHR* surface) override
		{
			const auto create =
				reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(get(instance, "vkCreateAndroidSurfaceKHR"));
			if (!create)
			{
				return VK_ERROR_EXTENSION_NOT_PRESENT;
			}
			VkAndroidSurfaceCreateInfoKHR info = {VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
			ANativeWindow* const window = WindowOf(handle);
			info.window = vkcompat::g_missing.ownWindow ? driver::UnseenWindow(window) : window;
			if (!info.window) // the app is not in front
			{
				return VK_ERROR_SURFACE_LOST_KHR;
			}
			return create(instance, &info, nullptr, surface);
		}
	};

	static bool createAndroidWsiDriver(WsiDriver** driver)
	{
		*driver = new AndroidWsiDriver();
		return true;
	}

	WsiBootstrap AndroidWSI = {"Android", createAndroidWsiDriver};
} // namespace dxvk::wsi
