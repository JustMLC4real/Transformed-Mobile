// ole32, shell32, shlwapi and winmm: starting COM, the user's folders, paths and the precision of the clock. Part of
// windows.h.
#pragma once
#include "win_types.h"

#define COINIT_APARTMENTTHREADED 2
#define CLSCTX_INPROC_SERVER 1
#define CSIDL_PERSONAL 5 // the user's documents

extern "C"
{
	HRESULT CoInitialize(LPVOID);
	HRESULT CoInitializeEx(LPVOID, DWORD);
	void CoUninitialize();
	HRESULT CoCreateInstance(REFCLSID, struct IUnknown*, DWORD, REFIID, LPVOID*);

	HRESULT SHGetFolderPathA(HWND, int, HANDLE, DWORD, LPSTR);
	HRESULT SHGetFolderPathW(HWND, int, HANDLE, DWORD, LPWSTR);
	BOOL PathAppendW(LPWSTR, LPCWSTR); // (guest/src/runtime/windows.cpp)

	UINT timeBeginPeriod(UINT);
}
