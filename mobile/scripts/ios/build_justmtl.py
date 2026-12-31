"""Builds the game's own Metal part (ios/justmtl) for iOS: libjustmtl.dylib. It stands beside JustVK, with the same way in, and
SASRT_RENDERER says which of the two draws (host/d3d9/d3d9.cpp).

Direct3D's side of it is JustVK's (the files of host/justvk itself, not those in its folder vulkan). They are compiled here
once more, with Metal's own headers under the names of Vulkan's, and with the namespace justvk called justmtl.

usage: SASRT_PLATFORM=ios python3 scripts/ios/build_justmtl.py
"""
import concurrent.futures
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, CLANGXX, IS_IOS, IS_SIMULATOR, PORT, TARGET, WORKERS, include, is_up_to_date, run  # noqa: E402

HOST = PORT / 'host'
METAL = PORT / 'ios/justmtl'
OUT = BUILD / 'justmtl'
OBJECTS = OUT / 'obj'
LIBRARY = OUT / 'libjustmtl.dylib'
# (Direct3D's own headers come with DXVK)
HEADERS = PORT / 'third_party/dxvk/include'
FLAGS = [TARGET, '-x', 'objective-c++', '-fobjc-arc', '-std=c++17', '-O2', '-fvisibility=hidden', '-DNDEBUG', '-Wall', '-Wextra',
         '-Wno-missing-field-initializers', '-Djustvk=justmtl', *include(METAL, HOST / 'justvk', HOST),
         *include(HEADERS / 'spirv/include', HEADERS / 'native/windows', HEADERS / 'native/directx', option='-isystem')]
if IS_SIMULATOR:
    FLAGS += ['-msse4.2']
FRAMEWORKS = [part for name in ('Foundation', 'Metal', 'QuartzCore') for part in ('-framework', name)]


def sources():
    direct3d = [*(HOST / 'justvk').glob('*.cpp'), *(HOST / 'justvk/shader').glob('*.cpp')]
    blocks = [HOST / 'd3d9/astc.cpp', HOST / 'd3d9/dxt.cpp']
    return sorted([*direct3d, *blocks, *METAL.glob('*.cpp'), *METAL.glob('*.mm')])


def compile_source(source):
    target = OBJECTS / ('_'.join(source.relative_to(PORT).parts) + '.o')
    if is_up_to_date(target):
        return target, ''
    result = run(CLANGXX, *FLAGS, '-MD', '-MF', target.with_suffix('.d'), '-c', source, '-o', target)
    if result.returncode:
        target.unlink(missing_ok=True)
    return target, result.stderr


def main():
    if not IS_IOS:
        sys.exit(__doc__)
    OBJECTS.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        results = list(pool.map(compile_source, sources()))
    print(''.join(errors for _, errors in results))
    if any(not target.exists() for target, _ in results):
        sys.exit('not built')
    result = run(CLANGXX, TARGET, '-dynamiclib', '-Wl,-dead_strip', '-Wl,-install_name,@rpath/libjustmtl.dylib',
                 *(target for target, _ in results), *FRAMEWORKS, '-o', LIBRARY)
    if result.returncode:
        sys.exit(result.stderr)
    print(f'{len(results)} sources, {LIBRARY.stat().st_size / 1e6:.1f} MB')


if __name__ == '__main__':
    main()
