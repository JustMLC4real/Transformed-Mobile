// A stand-in for <dinput.h>, DirectInput 8: what the game's input code names. guest/src/runtime/direct_input.cpp has
// the devices: a keyboard whose keys the host keeps, and one for each game pad, which the game then reads through
// XInput.
#pragma once
#include "unknwn.h"

#define DI_OK S_OK
#define DIENUM_CONTINUE 1
#define DISCL_EXCLUSIVE 1
#define DISCL_NONEXCLUSIVE 2
#define DISCL_FOREGROUND 4
#define DISCL_BACKGROUND 8
#define DISCL_NOWINKEY 16
#define DIEDFL_ATTACHEDONLY 1
#define DI8DEVTYPE_KEYBOARD 0x13
#define DI8DEVTYPE_JOYSTICK 0x14
#define DI8DEVTYPE_GAMEPAD 0x15
#define DIDEVTYPE_HID 0x10000
#define DIK_BACK 0x0E
#define DIK_SPACE 0x39

// ---- what a device is

typedef struct DIDEVICEINSTANCEA
{
	DWORD dwSize;
	GUID guidInstance, guidProduct;
	DWORD dwDevType;
	CHAR tszInstanceName[MAX_PATH], tszProductName[MAX_PATH];
	GUID guidFFDriver;
	WORD wUsagePage, wUsage;
} DIDEVICEINSTANCEA, *LPDIDEVICEINSTANCEA;

typedef const DIDEVICEINSTANCEA* LPCDIDEVICEINSTANCEA;
typedef BOOL(CALLBACK* LPDIENUMDEVICESCALLBACKA)(LPCDIDEVICEINSTANCEA, LPVOID);

typedef struct DIDEVCAPS
{
	DWORD dwSize, dwFlags, dwDevType, dwAxes, dwButtons, dwPOVs;
	DWORD dwFFSamplePeriod, dwFFMinTimeResolution, dwFirmwareRevision, dwHardwareRevision, dwFFDriverVersion;
} DIDEVCAPS, *LPDIDEVCAPS;

typedef struct DIPROPHEADER
{
	DWORD dwSize, dwHeaderSize, dwObj, dwHow;
} DIPROPHEADER;

// ---- what a device says

typedef struct DIDATAFORMAT
{
	DWORD dwSize, dwObjSize, dwFlags, dwDataSize, dwNumObjs;
	void* rgodf;
} DIDATAFORMAT;

typedef const DIDATAFORMAT* LPCDIDATAFORMAT;
extern "C" const DIDATAFORMAT c_dfDIKeyboard, c_dfDIMouse2, c_dfDIJoystick2;

typedef struct DIMOUSESTATE2
{
	LONG lX, lY, lZ;
	BYTE rgbButtons[8];
} DIMOUSESTATE2;

typedef struct DIJOYSTATE2
{
	LONG lX, lY, lZ, lRx, lRy, lRz;
	LONG rglSlider[2];
	DWORD rgdwPOV[4];
	BYTE rgbButtons[128];
	LONG lVX, lVY, lVZ, lVRx, lVRy, lVRz;
	LONG rglVSlider[2];
	LONG lAX, lAY, lAZ, lARx, lARy, lARz;
	LONG rglASlider[2];
	LONG lFX, lFY, lFZ, lFRx, lFRy, lFRz;
	LONG rglFSlider[2];
} DIJOYSTATE2;

// ---- the interfaces. Not all of their functions are here, and so not in Microsoft's order: only direct_input.cpp
// makes them

struct IDirectInputDevice8A : IUnknown
{
	virtual HRESULT GetCapabilities(LPDIDEVCAPS) = 0;
	virtual HRESULT GetProperty(const GUID&, DIPROPHEADER*) = 0;
	virtual HRESULT SetProperty(const GUID&, const DIPROPHEADER*) = 0;
	virtual HRESULT Acquire() = 0;
	virtual HRESULT Unacquire() = 0;
	virtual HRESULT GetDeviceState(DWORD, LPVOID) = 0;
	virtual HRESULT SetDataFormat(LPCDIDATAFORMAT) = 0;
	virtual HRESULT SetCooperativeLevel(HWND, DWORD) = 0;
	virtual HRESULT Poll() = 0;
	virtual HRESULT GetDeviceInfo(LPDIDEVICEINSTANCEA) = 0;
};

struct IDirectInput8A : IUnknown
{
	virtual HRESULT CreateDevice(REFGUID, IDirectInputDevice8A**, LPUNKNOWN) = 0;
	virtual HRESULT EnumDevices(DWORD, LPDIENUMDEVICESCALLBACKA, LPVOID, DWORD) = 0;
	virtual HRESULT GetDeviceStatus(REFGUID) = 0;
};

extern "C" HRESULT DirectInput8Create(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);

// ---- names of interfaces and devices

// clang-format off
DEFINE_GUID(IID_IDirectInput8A,  0xBF798030, 0x483A, 0x4DA2, 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00);
DEFINE_GUID(GUID_SysKeyboard,    0x6F1D2B61, 0xD5A0, 0x11CF, 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00);
DEFINE_GUID(GUID_SysKeyboardEm,  0x6F1D2B82, 0xD5A0, 0x11CF, 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00);
DEFINE_GUID(GUID_SysKeyboardEm2, 0x6F1D2B83, 0xD5A0, 0x11CF, 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00);
DEFINE_GUID(GUID_SysMouse,       0x6F1D2B60, 0xD5A0, 0x11CF, 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00);
DEFINE_GUID(GUID_SysMouseEm,     0x6F1D2B80, 0xD5A0, 0x11CF, 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00);
DEFINE_GUID(GUID_SysMouseEm2,    0x6F1D2B81, 0xD5A0, 0x11CF, 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00);
// clang-format on
