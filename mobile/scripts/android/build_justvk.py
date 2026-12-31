"""Builds the game's own Vulkan part (host/justvk) for Android: build/justvk/libjustvk.so. It stands beside DXVK, with the
same way in, and SASRT_RENDERER says which of the two draws (host/d3d9/d3d9.cpp).

usage: python scripts/android/build_justvk.py
"""
import concurrent.futures
import pathlib
import re
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import ANDROID_TARGET, BUILD, CLANGXX, PORT, WORKERS, include, is_up_to_date, run  # noqa: E402

SOURCE = PORT / 'host/justvk'
OUT = BUILD / 'justvk'
OBJECTS = OUT / 'obj'
LIBRARY = OUT / 'libjustvk.so'
# (Direct3D's and Vulkan's own headers come with DXVK)
HEADERS = PORT / 'third_party/dxvk/include'
FLAGS = [ANDROID_TARGET, '-std=c++17', '-O2', '-fPIC', '-fvisibility=hidden', '-ffunction-sections', '-DNDEBUG', '-Wall',
         '-Wextra', '-Wno-missing-field-initializers', *include(SOURCE, SOURCE / 'vulkan', PORT / 'host'),
         *include(HEADERS / 'vulkan/include', HEADERS / 'spirv/include', HEADERS / 'native/windows', HEADERS / 'native/directx',
                  option='-isystem')]


def compile_source(source):
    target = OBJECTS / (re.sub(r'[\\/]', '_', str(source.relative_to(PORT / 'host'))) + '.o')
    if is_up_to_date(target):
        return target, ''
    result = run(CLANGXX, *FLAGS, '-MMD', '-MF', target.with_suffix('.d'), '-c', source, '-o', target)
    if result.returncode:
        target.unlink(missing_ok=True)
    return target, result.stderr


def main():
    started = time.time()
    OBJECTS.mkdir(parents=True, exist_ok=True)
    sources = [*sorted(SOURCE.rglob('*.cpp')), *sorted((PORT / 'host/driver').glob('*.cpp'))]
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        results = list(pool.map(compile_source, sources))
    said = ''.join(errors for _, errors in results)
    print(said)
    if any(not target.exists() for target, _ in results):
        sys.exit('not built')
    result = run(CLANGXX, ANDROID_TARGET, '-shared', '-static-libstdc++', '-Wl,--gc-sections', '-Wl,--no-undefined',
                 '-Wl,-z,max-page-size=16384', '-Wl,-s', *(target for target, _ in results), '-landroid', '-lnativewindow', '-lmediandk', '-llog', '-ldl', '-o', LIBRARY)
    if result.returncode:
        sys.exit(result.stderr)
    print(f'{len(sources)} sources, {LIBRARY.stat().st_size / 1e6:.1f} MB, {time.time() - started:.0f}s')


if __name__ == '__main__':
    main()
