// user32 and a little of gdi32: windows, their messages, keys, the mouse, touch and the screen. Part of windows.h.
// The host has one window, as large as the screen (host/windows/user.cpp).
#pragma once
#include "win_types.h"

// ---- making a window

#define CS_VREDRAW 1
#define CS_HREDRAW 2
#define CS_DBLCLKS 8
#define WS_POPUP 0x80000000u
#define WS_CAPTION 0xC00000
#define WS_SYSMENU 0x80000
#define WS_MINIMIZEBOX 0x20000
#define WS_MAXIMIZEBOX 0x10000
#define SW_HIDE 0
#define SW_SHOW 5
#define SW_MINIMIZE 6
#define SW_RESTORE 9
#define SWP_NOZORDER 4
#define SWP_NOACTIVATE 0x10
#define SWP_NOSENDCHANGING 0x400

typedef struct tagWNDCLASSA
{
	UINT style;
	WNDPROC lpfnWndProc;
	int cbClsExtra, cbWndExtra;
	HINSTANCE hInstance;
	HICON hIcon;
	HCURSOR hCursor;
	HBRUSH hbrBackground;
	LPCSTR lpszMenuName, lpszClassName;
} WNDCLASSA;

extern "C"
{
	ATOM RegisterClassA(const WNDCLASSA*);
	HWND CreateWindowExA(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
	BOOL DestroyWindow(HWND);
	BOOL ShowWindow(HWND, int);
	BOOL UpdateWindow(HWND);
	BOOL SetWindowPos(HWND, HWND, int, int, int, int, UINT);
	BOOL SetWindowTextA(HWND, LPCSTR);
	BOOL GetClientRect(HWND, LPRECT);
	BOOL GetWindowRect(HWND, LPRECT);
	BOOL IsIconic(HWND);
	BOOL ScreenToClient(HWND, LPPOINT);
	BOOL ClientToScreen(HWND, LPPOINT);
	HWND WindowFromPoint(POINT);
}

// ---- messages

#define PM_REMOVE 1
#define QS_ALLINPUT 0x4FF
#define WM_DESTROY 2
#define WM_SIZE 5
#define WM_KILLFOCUS 8
#define WM_PAINT 0xF
#define WM_CLOSE 0x10
#define WM_QUIT 0x12
#define WM_ERASEBKGND 0x14
#define WM_ACTIVATEAPP 0x1C
#define WM_SETCURSOR 0x20
#define WM_COPYDATA 0x4A
#define WM_KEYDOWN 0x100
#define WM_SYSKEYDOWN 0x104
#define WM_SYSCOMMAND 0x112
#define WM_LBUTTONDOWN 0x201
#define WM_LBUTTONUP 0x202
#define WM_RBUTTONDOWN 0x204
#define WM_DEVICECHANGE 0x219
#define WM_ENTERSIZEMOVE 0x231
#define WM_EXITSIZEMOVE 0x232
#define WM_TOUCH 0x240

// with WM_SIZE, WM_SYSCOMMAND and WM_SETCURSOR
#define SIZE_RESTORED 0
#define SIZE_MINIMIZED 1
#define SIZE_MAXIMIZED 2
#define SC_CLOSE 0xF060
#define SC_KEYMENU 0xF100
#define HTCLIENT 1

typedef struct tagMSG
{
	HWND hwnd;
	UINT message;
	WPARAM wParam;
	LPARAM lParam;
	DWORD time;
	POINT pt;
} MSG, *LPMSG;

typedef struct tagCOPYDATASTRUCT
{
	ULONG_PTR dwData;
	DWORD cbData;
	PVOID lpData;
} COPYDATASTRUCT;

extern "C"
{
	BOOL PeekMessageA(LPMSG, HWND, UINT, UINT, UINT);
	int TranslateAcceleratorA(HWND, HACCEL, LPMSG);
	BOOL TranslateMessage(const MSG*);
	LRESULT DispatchMessageA(const MSG*);
	LRESULT DefWindowProcA(HWND, UINT, WPARAM, LPARAM);
	void PostQuitMessage(int);
	DWORD MsgWaitForMultipleObjects(DWORD, const HANDLE*, BOOL, DWORD, DWORD);
}

#define MB_ICONINFORMATION 0x40

extern "C" int MessageBoxA(HWND, LPCSTR, LPCSTR, UINT);

// ---- which window has the keys and the mouse

typedef struct tagGUITHREADINFO
{
	DWORD cbSize, flags;
	HWND hwndActive, hwndFocus, hwndCapture, hwndMenuOwner, hwndMoveSize, hwndCaret;
	RECT rcCaret;
} GUITHREADINFO;

extern "C"
{
	HWND GetForegroundWindow();
	HWND GetFocus();
	DWORD GetWindowThreadProcessId(HWND, LPDWORD);
	BOOL GetGUIThreadInfo(DWORD, GUITHREADINFO*);
	HWND SetCapture(HWND);
	BOOL ReleaseCapture();
}

// ---- keys

#define VK_SHIFT 16
#define VK_CONTROL 17
#define VK_ESCAPE 27
#define VK_F10 0x79
#define VK_LCONTROL 0xA2
#define VK_RCONTROL 0xA3
#define VK_LMENU 0xA4
#define VK_RMENU 0xA5
#define MAPVK_VSC_TO_VK 1
#define MAPVK_VK_TO_CHAR 2
#define MAPVK_VSC_TO_VK_EX 3

extern "C"
{
	HKL GetKeyboardLayout(DWORD);
	UINT MapVirtualKeyA(UINT, UINT);
	UINT MapVirtualKeyExA(UINT, UINT, HKL);
	int ToAsciiEx(UINT, UINT, const BYTE*, LPWORD, UINT, HKL);
}

// ---- the mouse, and icons

#define IDC_ARROW MAKEINTRESOURCEA(32512)
#define IDI_APPLICATION MAKEINTRESOURCEA(32512)

typedef struct tagCURSORINFO
{
	DWORD cbSize, flags;
	HCURSOR hCursor;
	POINT ptScreenPos;
} CURSORINFO, *PCURSORINFO;

extern "C"
{
	int ShowCursor(BOOL);
	HCURSOR LoadCursorA(HINSTANCE, LPCSTR);
	HCURSOR SetCursor(HCURSOR);
	BOOL SetCursorPos(int, int);
	BOOL GetCursorInfo(PCURSORINFO);
	BOOL ClipCursor(const RECT*);
	HICON LoadIconA(HINSTANCE, LPCSTR);
	HICON LoadIconW(HINSTANCE, LPCWSTR);
}

// ---- touch (the host sends the fingers as WM_TOUCH)

#define TWF_FINETOUCH 1
#define TWF_WANTPALM 2
#define TOUCHEVENTF_UP 4

typedef struct tagTOUCHINPUT
{
	LONG x, y;
	HANDLE hSource;
	DWORD dwID, dwFlags, dwMask, dwTime;
	ULONG_PTR dwExtraInfo;
	DWORD cxContact, cyContact;
} TOUCHINPUT, *PTOUCHINPUT;

extern "C" BOOL RegisterTouchWindow(HWND, ULONG);

// ---- the screen, and drawing on it without Direct3D

#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SM_CYCAPTION 4
#define SM_CYMENU 15
#define SM_CXFRAME 32
#define SM_DIGITIZER 94
#define MONITOR_DEFAULTTONEAREST 2
#define WHITE_BRUSH 0
#define BLACK_BRUSH 4

typedef struct tagPAINTSTRUCT
{
	HDC hdc;
	BOOL fErase;
	RECT rcPaint;
	BOOL fRestore, fIncUpdate;
	BYTE rgbReserved[32];
} PAINTSTRUCT, *LPPAINTSTRUCT;

extern "C"
{
	int GetSystemMetrics(int);
	HMONITOR MonitorFromWindow(HWND, DWORD);
	BOOL IsProcessDPIAware();

	HDC GetDC(HWND);
	int ReleaseDC(HWND, HDC);
	BOOL InvalidateRect(HWND, const RECT*, BOOL);
	HDC BeginPaint(HWND, LPPAINTSTRUCT);
	BOOL EndPaint(HWND, const PAINTSTRUCT*);
	int FillRect(HDC, const RECT*, HBRUSH);
	HGDIOBJ GetStockObject(int);
	COLORREF SetBkColor(HDC, COLORREF);
	COLORREF SetTextColor(HDC, COLORREF);
}
