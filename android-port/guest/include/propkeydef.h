// A stand-in for <propkeydef.h>: the names of properties, for the Sensor API (sensorsapi.h).
#pragma once
#include "guiddef.h"

typedef struct _tagpropertykey
{
	GUID fmtid;
	unsigned int pid;
} PROPERTYKEY;

typedef const PROPERTYKEY& REFPROPERTYKEY;

#ifndef DEFINE_PROPERTYKEY
#define DEFINE_PROPERTYKEY(name, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8, pid)                                       \
	constexpr PROPERTYKEY name = {{l, w1, w2, {b1, b2, b3, b4, b5, b6, b7, b8}}, pid}
#endif

#define IsEqualPropertyKey(a, b) ((a).pid == (b).pid && IsEqualGUID((a).fmtid, (b).fmtid))
