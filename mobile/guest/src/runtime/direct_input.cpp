// DirectInput: a keyboard, and the game pads that the host knows of. The game goes through these to find out which
// devices there are; what a pad does it then reads through XInput. There is no mouse.
#include <dinput.h>

// The descriptions of what a device says: only their addresses are used.

extern "C"
{
	extern const DIDATAFORMAT c_dfDIKeyboard = {}, c_dfDIMouse2 = {}, c_dfDIJoystick2 = {};
}

extern "C"
{
	void h_KeyState(unsigned char* keys); // 256 of them, by DirectInput's numbers
	int h_PadThere(unsigned int pad);
}

namespace
{
	const unsigned int kPads = 4;
	const unsigned int kPadId = 0x50414400; // "PAD", and its number: Data1 of the GUID that a pad gets

	struct Keyboard : IDirectInputDevice8A
	{
		HRESULT QueryInterface(REFIID, void**) { return E_NOINTERFACE; }

		ULONG AddRef() { return 1; }

		ULONG Release() { return 1; }

		HRESULT GetCapabilities(LPDIDEVCAPS) { return DI_OK; }

		HRESULT GetProperty(const GUID&, DIPROPHEADER*) { return DI_OK; }

		HRESULT SetProperty(const GUID&, const DIPROPHEADER*) { return DI_OK; }

		HRESULT Acquire() { return DI_OK; }

		HRESULT Unacquire() { return DI_OK; }

		HRESULT GetDeviceState(DWORD size, LPVOID data)
		{
			memset(data, 0, size);
			if (size == 256)
			{
				h_KeyState((unsigned char*)data);
			}
			return DI_OK;
		}

		HRESULT SetDataFormat(LPCDIDATAFORMAT) { return DI_OK; }

		HRESULT SetCooperativeLevel(HWND, DWORD) { return DI_OK; }

		HRESULT Poll() { return DI_OK; }

		HRESULT GetDeviceInfo(LPDIDEVICEINSTANCEA) { return E_FAIL; }
	} g_keyboard;

	struct Input : IDirectInput8A
	{
		HRESULT QueryInterface(REFIID, void**) { return E_NOINTERFACE; }

		ULONG AddRef() { return 1; }

		ULONG Release() { return 1; }

		HRESULT CreateDevice(REFGUID, IDirectInputDevice8A** out, LPUNKNOWN)
		{
			*out = &g_keyboard;
			return DI_OK;
		}

		HRESULT GetDeviceStatus(REFGUID) { return DI_OK; }

		HRESULT EnumDevices(DWORD, LPDIENUMDEVICESCALLBACKA found, LPVOID data, DWORD)
		{
			DIDEVICEINSTANCEA device;
			memset(&device, 0, sizeof device);
			device.dwSize = sizeof device;
			device.guidInstance = device.guidProduct = GUID_SysKeyboard;
			device.dwDevType = DI8DEVTYPE_KEYBOARD;
			strcpy_s(device.tszInstanceName, "Keyboard");
			strcpy_s(device.tszProductName, "Keyboard");
			found(&device, data);
			for (unsigned int i = 0; i < kPads; ++i)
			{
				if (h_PadThere(i))
				{
					memset(&device.guidInstance, 0, sizeof device.guidInstance);
					device.guidInstance.Data1 = kPadId + i;
					device.guidProduct = device.guidInstance;
					device.dwDevType = DI8DEVTYPE_GAMEPAD;
					strcpy_s(device.tszInstanceName, "Game pad");
					strcpy_s(device.tszProductName, "Game pad");
					found(&device, data);
				}
			}
			return DI_OK;
		}
	} g_input;
} // namespace

extern "C" HRESULT DirectInput8Create(HINSTANCE, DWORD, REFIID, LPVOID* out, LPUNKNOWN)
{
	*out = &g_input;
	return DI_OK;
}
