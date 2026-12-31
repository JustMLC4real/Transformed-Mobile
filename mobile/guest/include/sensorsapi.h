// A stand-in for <sensorsapi.h> and <portabledeviceapi.h>, the Windows Sensor API, as the game's steering by tilting
// uses it. On Android the host answers with the phone's own sensors (android/native/tilt.cpp).
#pragma once
#include "unknwn.h"
#include "propkeydef.h"

struct ISensor;
struct ISensorCollection;

typedef GUID SENSOR_ID, SENSOR_TYPE_ID, SENSOR_CATEGORY_ID;
typedef const GUID &REFSENSOR_ID, &REFSENSOR_TYPE_ID, &REFSENSOR_CATEGORY_ID;

enum SensorState
{
	SENSOR_STATE_READY,
	SENSOR_STATE_NOT_AVAILABLE,
	SENSOR_STATE_NO_DATA,
	SENSOR_STATE_INITIALIZING,
	SENSOR_STATE_ACCESS_DENIED,
	SENSOR_STATE_ERROR
};

// ---- a value of any type

typedef unsigned short VARTYPE;
typedef short VARIANT_BOOL;
#define VARIANT_TRUE ((VARIANT_BOOL)(-1))
#define VARIANT_FALSE ((VARIANT_BOOL)0)

enum
{
	VT_EMPTY = 0,
	VT_R4 = 4,
	VT_R8 = 5,
	VT_BSTR = 8,
	VT_UI1 = 17,
	VT_UI4 = 19,
	VT_LPWSTR = 31,
	VT_FILETIME = 64,
	VT_CLSID = 72,
	VT_VECTOR = 0x1000
};

struct CAUB
{
	ULONG cElems;
	UCHAR* pElems;
};

struct PROPVARIANT
{
	VARTYPE vt;
	WORD wReserved1, wReserved2, wReserved3;

	union
	{
		ULONG ulVal;
		UINT uintVal;
		float fltVal;
		double dblVal;
		LONGLONG hVal;
		FILETIME filetime;
		LPWSTR pwszVal;
		LPSTR pszVal;
		BSTR bstrVal;
		GUID* puuid;
		CAUB caub;
	};
};

extern "C" HRESULT PropVariantClear(PROPVARIANT*); // (guest/src/runtime/windows.cpp)

static inline void PropVariantInit(PROPVARIANT* value)
{
	memset(value, 0, sizeof(*value));
}

// ---- the interfaces. Not all of their functions are here, and so not in Microsoft's order

struct __declspec(uuid("6848f6f2-3155-4f86-b6f5-263eeeab3143")) IPortableDeviceValues : IUnknown
{
	virtual HRESULT SetUnsignedIntegerValue(REFPROPERTYKEY, ULONG) = 0;
	virtual HRESULT GetErrorValue(REFPROPERTYKEY, HRESULT*) = 0;
};

struct __declspec(uuid("0c15d503-d017-47ce-9016-7b3f978721cc")) PortableDeviceValues;

struct ISensorDataReport : IUnknown
{
	virtual HRESULT GetTimestamp(SYSTEMTIME*) = 0;
	virtual HRESULT GetSensorValue(REFPROPERTYKEY, PROPVARIANT*) = 0;
};

struct __declspec(uuid("5d8dcc91-4641-47e7-b7c3-b74f48a6c391")) ISensorEvents : IUnknown
{
	virtual HRESULT OnStateChanged(ISensor*, SensorState) = 0;
	virtual HRESULT OnDataUpdated(ISensor*, ISensorDataReport*) = 0;
	virtual HRESULT OnEvent(ISensor*, REFGUID, IPortableDeviceValues*) = 0;
	virtual HRESULT OnLeave(REFSENSOR_ID) = 0;
};

struct __declspec(uuid("9b3b0b86-266a-4aad-b21f-fde5501001b7")) ISensorManagerEvents : IUnknown
{
	virtual HRESULT OnSensorEnter(ISensor*, SensorState) = 0;
};

struct ISensor : IUnknown
{
	virtual HRESULT GetID(SENSOR_ID*) = 0;
	virtual HRESULT GetCategory(SENSOR_CATEGORY_ID*) = 0;
	virtual HRESULT GetType(SENSOR_TYPE_ID*) = 0;
	virtual HRESULT GetFriendlyName(BSTR*) = 0;
	virtual HRESULT GetProperty(REFPROPERTYKEY, PROPVARIANT*) = 0;
	virtual HRESULT SetProperties(IPortableDeviceValues*, IPortableDeviceValues**) = 0;
	virtual HRESULT SupportsDataField(REFPROPERTYKEY, VARIANT_BOOL*) = 0;
	virtual HRESULT GetState(SensorState*) = 0;
	virtual HRESULT GetData(ISensorDataReport**) = 0;
	virtual HRESULT GetEventInterest(GUID**, ULONG*) = 0;
	virtual HRESULT SetEventInterest(GUID*, ULONG) = 0;
	virtual HRESULT SetEventSink(ISensorEvents*) = 0;
};

struct __declspec(uuid("23571e11-e545-4dd8-a337-b89bf44b10df")) ISensorCollection : IUnknown
{
	virtual HRESULT GetAt(ULONG, ISensor**) = 0;
	virtual HRESULT GetCount(ULONG*) = 0;
	virtual HRESULT Add(ISensor*) = 0;
	virtual HRESULT Remove(ISensor*) = 0;
	virtual HRESULT RemoveByID(REFSENSOR_ID) = 0;
	virtual HRESULT Clear() = 0;
};

struct __declspec(uuid("bd77db67-45a8-42dc-8d00-6dcf15f8377a")) ISensorManager : IUnknown
{
	virtual HRESULT GetSensorsByCategory(REFSENSOR_CATEGORY_ID, ISensorCollection**) = 0;
	virtual HRESULT GetSensorsByType(REFSENSOR_TYPE_ID, ISensorCollection**) = 0;
	virtual HRESULT GetSensorByID(REFSENSOR_ID, ISensor**) = 0;
	virtual HRESULT SetEventSink(ISensorManagerEvents*) = 0;
	virtual HRESULT RequestPermissions(HWND, ISensorCollection*, BOOL) = 0;
};

#ifndef IID_PPV_ARGS
#define IID_PPV_ARGS(out) __uuidof(**(out)), reinterpret_cast<void**>(out)
#endif

// ---- names of classes, sensors and events

// clang-format off
DEFINE_GUID(CLSID_SensorManager,          0x77A1C827, 0xFCD2, 0x4689, 0x89, 0x15, 0x9D, 0x61, 0x3C, 0xC5, 0xFA, 0x3E);
DEFINE_GUID(CLSID_SensorCollection,       0x79C43ADB, 0xA429, 0x469F, 0xAA, 0x39, 0x2F, 0x2B, 0x74, 0xB7, 0x59, 0x37);
DEFINE_GUID(SENSOR_CATEGORY_ALL,          0xC317C286, 0xC468, 0x4288, 0x99, 0x75, 0xD4, 0xC4, 0x58, 0x7C, 0x44, 0x2C);
DEFINE_GUID(SENSOR_TYPE_ACCELEROMETER_3D, 0xC2FB0F5F, 0xE2D2, 0x4C78, 0xBC, 0xD0, 0x35, 0x2A, 0x95, 0x82, 0x81, 0x9D);
DEFINE_GUID(SENSOR_EVENT_DATA_UPDATED,    0x2ED0F2A4, 0x0087, 0x41D3, 0x87, 0xDB, 0x67, 0x73, 0x37, 0x0B, 0x3C, 0x88);
// clang-format on
