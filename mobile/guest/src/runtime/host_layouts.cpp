// The structures of Windows that the game and the host hand to each other. The host has its own descriptions of them
// (host/windows/, host/d3d9/), so what those count on is checked here.
#include <windows.h>
#include <xinput.h>

static_assert(sizeof(MSG) == 48 && offsetof(MSG, wParam) == 16 && offsetof(MSG, time) == 32, "Message, user.cpp");
static_assert(offsetof(WNDCLASSA, lpfnWndProc) == 8, "WindowClass, user.cpp");
static_assert(sizeof(GUITHREADINFO) == 72 && offsetof(GUITHREADINFO, hwndActive) == 8, "GuiThreadInfo, user.cpp");
static_assert(sizeof(CURSORINFO) == 24 && offsetof(CURSORINFO, hCursor) == 8, "CursorInfo, user.cpp");
static_assert(sizeof(PAINTSTRUCT) == 72, "U_BeginPaint, user.cpp");
static_assert(sizeof(TOUCHINPUT) == 48 && offsetof(TOUCHINPUT, dwID) == 16, "Finger, input.cpp");
static_assert(sizeof(XINPUT_STATE) == 16, "PadState, input.cpp");
static_assert(
	sizeof(SYSTEM_INFO) == 48 && offsetof(SYSTEM_INFO, dwNumberOfProcessors) == 32, "SystemInfo, kernel_system.cpp");
static_assert(sizeof(WIN32_FIND_DATAA) == 320, "FindData, kernel_files.cpp");
static_assert(sizeof(wchar_t) == 2 && sizeof(DWORD) == 4 && sizeof(LONG) == 4, "guest.h");
