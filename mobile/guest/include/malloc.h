// Microsoft's C library and Android's have this header. What the game wants of it Apple has in others.
#pragma once
#ifdef __APPLE__
#include <alloca.h>
#include <stdlib.h>
#else
#include_next <malloc.h>
#endif
