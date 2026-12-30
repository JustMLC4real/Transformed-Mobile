// A stand-in for <guiddef.h>: the numbers of 128 bits by which COM names its interfaces and classes.
#pragma once

#ifndef GUID_DEFINED
#define GUID_DEFINED

typedef struct _GUID
{
	unsigned int Data1;
	unsigned short Data2, Data3;
	unsigned char Data4[8];
} GUID;
#endif

typedef GUID IID, CLSID, UUID, *LPGUID;
#define REFGUID const GUID&
#define REFIID const IID&
#define REFCLSID const IID&

inline bool operator==(const GUID& a, const GUID& b)
{
	return __builtin_memcmp(&a, &b, sizeof(GUID)) == 0;
}

inline bool operator!=(const GUID& a, const GUID& b)
{
	return !(a == b);
}

#define IsEqualGUID(a, b) ((a) == (b))

#define DEFINE_GUID(name, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8)                                                   \
	constexpr GUID name = {l, w1, w2, {b1, b2, b3, b4, b5, b6, b7, b8}}

constexpr GUID GUID_NULL = {0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}};

// The GUID that goes with a type: __CRT_UUID_DECL (unknwn.h) gives it for each interface of DirectX.
template <class T>
constexpr GUID SlUuidOf_()
{
	return T::SlUuid_();
}
