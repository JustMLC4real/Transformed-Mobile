/* The reading part of libarchive for this port, with its own settings for Android and iOS. */
#ifdef __APPLE__
#include "config_apple.h"
#else
#include "android.h"
#endif
#undef HAVE_LIBLZMA
#undef HAVE_LZMA_H
#define HAVE_LIBLZMA 1
#define HAVE_LZMA_H 1
#define HAVE_LIBZ 1
#define HAVE_ZLIB_H 1
#undef HAVE_BZLIB_H
#undef HAVE_LIBBZ2
