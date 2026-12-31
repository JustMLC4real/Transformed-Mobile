// The Windows interface's types, handles, error values and small macros. Part of windows.h.
//
// A LONG and a DWORD are numbers of 32 bits, as on Windows. Android's own long has 64, so it is used nowhere here.
#pragma once
#include <stdint.h>

// ---- words that say nothing to this compiler

#define WINAPI
#define CALLBACK
#define APIENTRY
#define STDMETHODCALLTYPE
#define PASCAL
#define FAR
#define NEAR
#define IN
#define OUT
#define CONST_VTBL const
#define VOID void
#define DECLSPEC_SELECTANY __attribute__((weak))
#define __MSABI_LONG(x) x

// ---- numbers

#define TRUE 1
#define FALSE 0

typedef int BOOL, INT, WINBOOL;
typedef BOOL* LPBOOL;
typedef unsigned int UINT, UINT32;
typedef int LONG, *PLONG, *LPLONG;
typedef unsigned int ULONG, DWORD, *PDWORD, *LPDWORD, COLORREF;
typedef int HRESULT, NTSTATUS;
typedef short SHORT;
typedef unsigned short USHORT, WORD, UINT16, ATOM, *LPWORD;
typedef signed char INT8;
typedef unsigned char BYTE, UCHAR, UINT8, *LPBYTE;
typedef long long LONGLONG, LONG64;
typedef unsigned long long ULONGLONG, UINT64, DWORD64, ULONG64;
typedef float FLOAT;
typedef double DOUBLE;

// ---- text

typedef char CHAR, *LPSTR;
typedef const char *LPCSTR, *PCSTR;
typedef wchar_t WCHAR, *LPWSTR, *BSTR;
typedef const wchar_t* LPCWSTR;
typedef LPCSTR LPCTSTR;

// ---- pointers, and numbers as large as one

typedef void *PVOID, *LPVOID;
typedef const void* LPCVOID;
typedef intptr_t INT_PTR, LONG_PTR;
typedef uintptr_t UINT_PTR, ULONG_PTR, DWORD_PTR, SIZE_T, *PDWORD_PTR;

// ---- handles

typedef void *HANDLE, **PHANDLE, **LPHANDLE;
typedef HANDLE HGLOBAL;
typedef void* HGDIOBJ;
#define INVALID_HANDLE_VALUE ((HANDLE)(LONG_PTR)(-1))

// each its own type, so that one can't be taken for another
// clang-format off
#define DECLARE_HANDLE(name) typedef struct name##__ { int unused; } *name
// clang-format on
DECLARE_HANDLE(HACCEL);
DECLARE_HANDLE(HBRUSH);
DECLARE_HANDLE(HDC);
DECLARE_HANDLE(HICON);
DECLARE_HANDLE(HINSTANCE);
DECLARE_HANDLE(HKL);
DECLARE_HANDLE(HMENU);
DECLARE_HANDLE(HMONITOR);
DECLARE_HANDLE(HRSRC);
DECLARE_HANDLE(HTOUCHINPUT);
DECLARE_HANDLE(HWND);
typedef HICON HCURSOR;
typedef HINSTANCE HMODULE;

// ---- what goes with a window's message, and functions that Windows calls

typedef UINT_PTR WPARAM;
typedef LONG_PTR LPARAM, LRESULT;
typedef LRESULT(CALLBACK* WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef DWORD(WINAPI* LPTHREAD_START_ROUTINE)(LPVOID);
typedef INT_PTR(WINAPI* FARPROC)();

// ---- structures that several parts use

typedef struct tagPOINT
{
	LONG x, y;
} POINT, *LPPOINT;

typedef struct tagSIZE
{
	LONG cx, cy;
} SIZE;

typedef struct tagRECT
{
	LONG left, top, right, bottom;
} RECT, *LPRECT;

typedef union _LARGE_INTEGER
{
	struct
	{
		DWORD LowPart;
		LONG HighPart;
	};

	struct
	{
		DWORD LowPart;
		LONG HighPart;
	} u;

	LONGLONG QuadPart;
} LARGE_INTEGER, *PLARGE_INTEGER;

typedef struct _LUID
{
	DWORD LowPart;
	LONG HighPart;
} LUID, *PLUID;

// for Direct3D
typedef struct tagPALETTEENTRY
{
	BYTE peRed, peGreen, peBlue, peFlags;
} PALETTEENTRY;

typedef struct _RGNDATAHEADER
{
	DWORD dwSize, iType, nCount, nRgnSize;
	RECT rcBound;
} RGNDATAHEADER;

typedef struct _RGNDATA
{
	RGNDATAHEADER rdh;
	char Buffer[1];
} RGNDATA;

// ---- how a function of COM or Direct3D went

#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define E_FAIL ((HRESULT)0x80004005)
#define E_INVALIDARG ((HRESULT)0x80070057)
#define E_NOINTERFACE ((HRESULT)0x80004002)
#define E_NOTIMPL ((HRESULT)0x80004001)
#define E_OUTOFMEMORY ((HRESULT)0x8007000E)
#define E_POINTER ((HRESULT)0x80004003)
#define FAILED(hr) (((HRESULT)(hr)) < 0)
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define MAKE_HRESULT(severity, facility, code)                                                                         \
	((HRESULT)(((unsigned int)(severity) << 31) | ((unsigned int)(facility) << 16) | ((unsigned int)(code))))
#define HRESULT_FROM_WIN32(error)                                                                                      \
	((HRESULT)(error) <= 0 ? (HRESULT)(error) : (HRESULT)(((error) & 0xFFFF) | 0x80070000))

// ---- numbers taken apart and put together, and memory

#define LOWORD(value) ((WORD)(((DWORD_PTR)(value)) & 0xffff))
#define RGB(red, green, blue) ((COLORREF)(((BYTE)(red) | ((WORD)((BYTE)(green)) << 8)) | (((DWORD)(BYTE)(blue)) << 16)))
#define ZeroMemory(memory, size) memset((memory), 0, (size))
