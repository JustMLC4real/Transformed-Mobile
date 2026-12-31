// The Windows functions of user32 the game uses for its window: there is one, which covers the screen.
//
// On Windows a program takes the messages about its window from a queue and hands each to its window procedure. Here
// what the app tells (HostPostMessage, from input.cpp mostly) comes in that queue, and the game takes it from there on
// its main thread as it is used to.
#include "user.h"
#include "next_game.h"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <time.h>

ANativeWindow* g_window;
int g_windowWidth = 1280, g_windowHeight = 720;
std::mutex g_userLock;

namespace
{
	enum WindowMessage : u32
	{
		kCreate = 0x01,
		kDestroy = 0x02,
		kSize = 0x05,
		kActivate = 0x06,
		kGotFocus = 0x07,
		kQuit = 0x12,
		kActivateApplication = 0x1C,
	};

	// MSG
	struct Message
	{
		Handle window;
		u32 message;
		u64 wParam;
		i64 lParam;
		u32 time;
		i32 x, y;
	};

	std::condition_variable g_messageCame;
	std::deque<Message> g_queue;
	typedef i64 WindowProcedure(Handle window, u32 message, u64 wParam, i64 lParam);
	WindowProcedure* g_windowProcedure; // in the game
	bool g_isShown;
	int g_cursorCount;

	i64 Send(u32 message, u64 wParam, i64 lParam)
	{
		return g_windowProcedure ? g_windowProcedure(kWindowHandle, message, wParam, lParam) : 0;
	}

	// ---- the window

	// The start of WNDCLASSA
	struct WindowClass
	{
		u32 style;
		WindowProcedure* procedure;
	};

	u32 U_RegisterClassA(const WindowClass* windowClass)
	{
		g_windowProcedure = windowClass->procedure;
		return 1;
	}

	// (four more arguments follow)
	Handle U_CreateWindowExA(u32, const char*, const char* title, u32, i32, i32, i32 width, i32 height)
	{
		Log("window \"%s\" %dx%d asked, %dx%d given", title, width, height, g_windowWidth, g_windowHeight);
		Send(kCreate, 0, 0);
		return kWindowHandle;
	}

	int U_ShowWindow(Handle, i32 how)
	{
		if (how && !g_isShown)
		{
			g_isShown = true;
			Send(kActivateApplication, 1, 0);
			Send(kActivate, 1, 0);
			Send(kGotFocus, 0, 0);
			Send(kSize, 0, i32(u32(g_windowHeight) << 16 | u32(g_windowWidth)));
		}
		return 1;
	}

	int U_DestroyWindow(Handle)
	{
		Send(kDestroy, 0, 0);
		return 1;
	}

	struct Rectangle
	{
		i32 left, top, right, bottom;
	};

	int U_GetClientRect(Handle, Rectangle* out)
	{
		*out = {0, 0, g_windowWidth, g_windowHeight};
		return 1;
	}

	i32 U_GetSystemMetrics(i32 what)
	{
		const i32 kScreenWidth = 0, kScreenHeight = 1, kTouchScreen = 94;
		const i32 kReadyForManyFingers = 0xC1;
		static const bool hasTouch = strstr(g_commandLine.c_str(), "touch") != nullptr;
		switch (what)
		{
		case kScreenWidth:
			return g_windowWidth;
		case kScreenHeight:
			return g_windowHeight;
		case kTouchScreen:
			return hasTouch ? kReadyForManyFingers : 0;
		default:
			return 0;
		}
	}

	// GUITHREADINFO
	struct GuiThreadInfo
	{
		u32 size, flags;
		Handle activeWindow, focusedWindow;
		Handle otherWindows[4];
		Rectangle caret;
	};

	int U_GetGUIThreadInfo(u32, GuiThreadInfo* out)
	{
		*out = {out->size, 0, kWindowHandle, kWindowHandle, {}, {}};
		return 1;
	}

	u32 U_GetWindowThreadProcessId(Handle, u32* process)
	{
		if (process)
		{
			*process = 1;
		}
		return 1;
	}

	Handle U_BeginPaint(Handle, void* paint)
	{
		const size_t kPaintStructSize = 72;
		memset(paint, 0, kPaintStructSize);
		return 0;
	}

	int U_MessageBoxA(Handle, const char* text, const char* title, u32)
	{
		Log("message box: %s: %s", title ? title : "", text ? text : "");
		return 1;
	}

	// ---- the mouse, which isn't there

	// CURSORINFO
	struct CursorInfo
	{
		u32 size, flags;
		Handle cursor;
		i32 x, y;
	};

	int U_GetCursorInfo(CursorInfo* out)
	{
		*out = {out->size, 0, 0, 0, 0};
		return 1;
	}

	int U_ShowCursor(u32 isShown)
	{
		return isShown ? ++g_cursorCount : --g_cursorCount;
	}

	// ---- messages

	int U_PeekMessageA(Message* out, Handle, u32, u32, u32 flags)
	{
		const u32 kRemove = 1;
		std::lock_guard<std::mutex> hold(g_userLock);
		if (g_queue.empty())
		{
			return 0;
		}
		*out = g_queue.front();
		if (flags & kRemove)
		{
			g_queue.pop_front();
		}
		return 1;
	}

	i64 U_DispatchMessageA(const Message* message)
	{
		return Send(message->message, message->wParam, message->lParam);
	}

	void U_PostQuitMessage(i32 code)
	{
		HostPostMessage(kQuit, u32(code), 0);
	}

	// (the game only waits for messages with it, not for handles)
	u32 U_MsgWaitForMultipleObjects(u32, const Handle*, i32, u32 milliseconds, u32)
	{
		const u32 kTimedOut = 258;
		const auto hasMessage = []
		{
			return !g_queue.empty();
		};
		std::unique_lock<std::mutex> hold(g_userLock);
		return g_messageCame.wait_for(hold, std::chrono::milliseconds(milliseconds), hasMessage) ? 0 : kTimedOut;
	}

	// ---- functions of which only the answer matters

	int U_Yes()
	{
		return 1;
	}

	Handle U_Nothing()
	{
		return 0;
	}

	Handle U_TheWindow()
	{
		return kWindowHandle;
	}

	Handle U_SomeHandle()
	{
		return 0x20020;
	}

	u32 U_MapVirtualKeyA(u32, u32)
	{
		return 0;
	}

#define ANSWER(name, answer) {#name, (void*)&U_##answer}

	const Export user[] = {
		USER_EXPORT(RegisterClassA),
		USER_EXPORT(CreateWindowExA),
		USER_EXPORT(ShowWindow),
		USER_EXPORT(DestroyWindow),
		USER_EXPORT(GetClientRect),
		{"GetWindowRect", (void*)&U_GetClientRect},
		USER_EXPORT(GetSystemMetrics),
		USER_EXPORT(GetGUIThreadInfo),
		USER_EXPORT(GetWindowThreadProcessId),
		USER_EXPORT(BeginPaint),
		USER_EXPORT(MessageBoxA),
		USER_EXPORT(GetCursorInfo),
		USER_EXPORT(ShowCursor),
		USER_EXPORT(PeekMessageA),
		USER_EXPORT(DispatchMessageA),
		USER_EXPORT(PostQuitMessage),
		USER_EXPORT(MsgWaitForMultipleObjects),
		USER_EXPORT(MapVirtualKeyA),
		{"MapVirtualKeyExA", (void*)&U_MapVirtualKeyA},

		ANSWER(ClientToScreen, Yes),
		ANSWER(ClipCursor, Yes),
		ANSWER(EndPaint, Yes),
		ANSWER(FillRect, Yes),
		ANSWER(InvalidateRect, Yes),
		ANSWER(IsProcessDPIAware, Yes),
		ANSWER(ReleaseCapture, Yes),
		ANSWER(ScreenToClient, Yes),
		ANSWER(SetCursorPos, Yes),
		ANSWER(SetWindowPos, Yes),
		ANSWER(SetWindowTextA, Yes),
		ANSWER(TranslateMessage, Yes),
		ANSWER(UpdateWindow, Yes),

		ANSWER(DefWindowProcA, Nothing),
		ANSWER(IsIconic, Nothing),
		ANSWER(SetBkColor, Nothing),
		ANSWER(SetCapture, Nothing),
		ANSWER(SetCursor, Nothing),
		ANSWER(SetTextColor, Nothing),
		ANSWER(ToAsciiEx, Nothing),
		ANSWER(TranslateAcceleratorA, Nothing),

		ANSWER(GetFocus, TheWindow),
		ANSWER(WindowFromPoint, TheWindow),

		ANSWER(GetKeyboardLayout, SomeHandle),
		ANSWER(GetStockObject, SomeHandle),
		ANSWER(LoadCursorA, SomeHandle),
		ANSWER(LoadIconA, SomeHandle),
		ANSWER(LoadIconW, SomeHandle),
	};
	EXPORTS(user);
} // namespace

u32 MessageTime()
{
	timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return u32(now.tv_sec * 1000 + now.tv_nsec / 1000000);
}

void HostPostMessage(u32 message, u64 wParam, i64 lParam)
{
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		g_queue.push_back({kWindowHandle, message, wParam, lParam, MessageTime(), 0, 0});
	}
	g_messageCame.notify_all();
}

void ForgetWindow()
{
	std::lock_guard<std::mutex> hold(g_userLock);
	g_queue.clear();
	g_windowProcedure = nullptr;
	g_isShown = false;
	g_cursorCount = 0;
}
