"""Compiles the shaders in build/shaders (*.hlsl -> *.cso) with Windows' d3dcompiler_47.dll, which Android lacks.

Without "local" it first fetches those the game asked for on the connected device and didn't get, and puts the results there.

usage: python scripts/make_shaders.py [local]
"""
import ctypes
import sys

from common import ADB, BUILD, run

SHADERS = BUILD / 'shaders'
ON_DEVICE = '/data/local/tmp/game/shaders'
LOCAL = 'local' in sys.argv


class Macro(ctypes.Structure):
    _fields_ = [('name', ctypes.c_char_p), ('value', ctypes.c_char_p)]


def adb(*command):
    return '' if LOCAL else run(ADB, *command).stdout


def blob_bytes(blob):
    """What is in a Direct3D blob: a COM object, whose fourth method gives the place and fifth the size."""
    methods = ctypes.cast(ctypes.cast(blob, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
    get_pointer = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)(methods[3])
    get_size = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(methods[4])
    return ctypes.string_at(get_pointer(blob), get_size(blob))


def load_compiler():
    function = ctypes.WinDLL('d3dcompiler_47.dll').D3DCompile
    function.restype = ctypes.c_long
    return function


def compile_source(compiler, source, entry, target, macros=()):
    """The program, or None and what is wrong with it. All in bytes; macros: names and values."""
    macro_table = (Macro * (len(macros) + 1))(*(Macro(name, value) for name, value in macros))  # an empty one ends it
    code, messages = ctypes.c_void_p(), ctypes.c_void_p()
    result = compiler(ctypes.c_char_p(source), ctypes.c_size_t(len(source)), None, macro_table if macros else None, None,
                      ctypes.c_char_p(entry), ctypes.c_char_p(target), ctypes.c_uint(0), ctypes.c_uint(0),
                      ctypes.byref(code), ctypes.byref(messages))
    if result == 0:
        return blob_bytes(code), ''
    return None, blob_bytes(messages).decode(errors='replace')[:300] if messages else hex(result & 0xFFFFFFFF)


def compile_shader(compiler, path):
    """Returns whether it worked."""
    head, _, source = path.read_bytes().partition(b'\n\n')
    entry, target, *macro_lines = head.split(b'\n')
    macros = [line.split(b'=', 1) for line in macro_lines if line]
    code, messages = compile_source(compiler, source, entry, target, macros)
    if code is not None:
        path.with_suffix('.cso').write_bytes(code)
    print(path.stem, target.decode(), [line.decode() for line in macro_lines if line], messages or 'ok')
    return code is not None


def main():
    SHADERS.mkdir(parents=True, exist_ok=True)
    for name in adb('shell', f'ls {ON_DEVICE}').split():
        if name.endswith('.hlsl') and not (SHADERS / name).exists():
            adb('pull', f'{ON_DEVICE}/{name}', SHADERS / name)
    compiler = load_compiler()
    for path in sorted(SHADERS.glob('*.hlsl')):
        if compile_shader(compiler, path):
            adb('push', path.with_suffix('.cso'), f'{ON_DEVICE}/')
        elif LOCAL:
            sys.exit(1)


if __name__ == '__main__':
    main()
