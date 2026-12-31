// A stand-in for <unknwn.h>: IUnknown, which every interface of COM and Direct3D begins with, and the macros that
// DirectX's own headers (third_party/dxvk) declare theirs with.
#pragma once
#include "windows.h"

#define interface struct
#define PURE = 0
#define THIS_
#define THIS void
#define STDMETHOD(method) virtual HRESULT method
#define STDMETHOD_(type, method) virtual type method
#define DECLARE_INTERFACE(name) struct name
#define DECLARE_INTERFACE_(name, base) struct name : public base
#define DECLARE_INTERFACE_IID_(name, base, id) struct name : public base
#define MIDL_INTERFACE(id) struct
#define BEGIN_INTERFACE
#define END_INTERFACE
#define DUMMYUNIONNAME
#define DUMMYSTRUCTNAME
#define __C89_NAMELESS
#define __C89_NAMELESSSTRUCTNAME
#define __C89_NAMELESSUNIONNAME
#define STDAPI extern "C" HRESULT

#ifndef __CRT_UUID_DECL
#define __CRT_UUID_DECL(type, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8)                                               \
	extern "C++"                                                                                                       \
	{                                                                                                                  \
		template <>                                                                                                    \
		constexpr GUID SlUuidOf_<type>()                                                                               \
		{                                                                                                              \
			return GUID{l, w1, w2, {b1, b2, b3, b4, b5, b6, b7, b8}};                                                  \
		}                                                                                                              \
	}
#endif

#ifndef __IUnknown_INTERFACE_DEFINED__
#define __IUnknown_INTERFACE_DEFINED__

struct IUnknown
{
	virtual HRESULT QueryInterface(REFIID, void**) = 0;
	virtual ULONG AddRef() = 0;
	virtual ULONG Release() = 0;
};

typedef IUnknown* LPUNKNOWN;
DEFINE_GUID(IID_IUnknown, 0, 0, 0, 0xC0, 0, 0, 0, 0, 0, 0, 0x46);
#endif

#ifndef DEFINE_ENUM_FLAG_OPERATORS
#define DEFINE_ENUM_FLAG_OPERATORS(type)
#endif
