// A stand-in for <windows.h>: the parts of the Windows interface that the game uses, by subject. The types have the
// sizes of those on 64-bit Windows: pointers and handles have 64 bits, and LONG and DWORD have 32.
//
// The functions are only declared here. Most are in the host (host/windows/kernel_*.cpp, host/windows/user.cpp), some
// in guest/src/runtime/windows.cpp. Names, values and layouts are Microsoft's. What the game doesn't use is left out.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <wchar.h>
#include "guiddef.h"

#include "win_types.h"
#include "win_kernel.h"
#include "win_user.h"
#include "unknwn.h"
#include "win_shell.h"
