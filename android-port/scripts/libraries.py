"""The libraries of others in host/libraries that the port has on every system: which files, and how they are compiled."""
from common import BUILD, PORT, include

JXRLIB = PORT / 'host/libraries/jxr'
LIBARCHIVE = PORT / 'host/libraries/libarchive'
LIBLZMA = PORT / 'host/libraries/liblzma'
JXR_FLAGS = ['-D__ANSI__', '-DDISABLE_PERF_MEASUREMENT', *include(JXRLIB / 'image/sys', JXRLIB / 'common/include')]
ART_FLAGS = [*JXR_FLAGS, '-ffp-contract=off', *include(BUILD / 'gen')]  # the same pictures on every device


def jxrlib_sources():
    """JPEG XR pictures: only what reads them."""
    shared = ('adapthuff', 'image', 'strcodec', 'strPredQuant', 'strTransform')
    decoder = ('decode', 'postprocess', 'segdec', 'strdec', 'strInvTransform', 'strPredQuantDec')
    return [JXRLIB / f'image/sys/{name}.c' for name in shared] + [JXRLIB / f'image/decode/{name}.c' for name in decoder]


def library_sources():
    return [*jxrlib_sources(), *sorted(LIBARCHIVE.glob('*.c')), *sorted(LIBLZMA.rglob('*.c'))]


def library_flags(source):
    if JXRLIB in source.parents:
        return [*JXR_FLAGS, '-Wno-error=implicit-function-declaration', *include(JXRLIB / 'image/decode')]
    if LIBLZMA in source.parents:
        folders = ('.', 'sys', 'api', 'common', 'check', 'lz', 'lzma', 'delta', 'simple', 'rangecoder')
        return ['-DHAVE_CONFIG_H', *include(*(LIBLZMA / folder for folder in folders))]
    return ['-DHAVE_CONFIG_H', *include(LIBARCHIVE, LIBLZMA / 'api')]
