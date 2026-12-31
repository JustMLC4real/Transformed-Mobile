"""Builds the game's own Vulkan part (host/justvk) for iOS: libjustvk.dylib. MoltenVK stands under it there, as iOS has no
Vulkan itself.

usage: SASRT_PLATFORM=ios python3 scripts/ios/build_justvk_ios.py     (or ios-simulator)
"""
import concurrent.futures
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, CLANGXX, IS_IOS, IS_SIMULATOR, PORT, TARGET, WORKERS, include, is_up_to_date, run  # noqa: E402

HOST = PORT / 'host'
OUT = BUILD / 'justvk'
OBJECTS = OUT / 'obj'
LIBRARY = OUT / 'libjustvk.dylib'
ONLY_FOR_ANDROID = re.compile(r'_android$|^own_window$')
# (Direct3D's and Vulkan's own headers come with DXVK)
HEADERS = PORT / 'third_party/dxvk/include'
FLAGS = [TARGET, '-std=c++17', '-O2', '-fvisibility=hidden', '-DNDEBUG', '-Wall', '-Wextra', '-Wno-missing-field-initializers',
         *include(HOST / 'justvk', HOST / 'justvk/vulkan', HOST),
         *include(HEADERS / 'vulkan/include', HEADERS / 'spirv/include', HEADERS / 'native/windows', HEADERS / 'native/directx',
                  option='-isystem')]
if IS_SIMULATOR:
    FLAGS += ['-msse4.2']


def sources():
    found = [*(HOST / 'justvk').rglob('*.cpp'), *(HOST / 'justvk').rglob('*.mm'), *(HOST / 'driver').glob('*.cpp')]
    return sorted(source for source in found if not ONLY_FOR_ANDROID.search(source.stem))


def compile_source(source):
    target = OBJECTS / ('_'.join(source.relative_to(HOST).parts) + '.o')
    if is_up_to_date(target):
        return target, ''
    objective_c = ['-fobjc-arc'] if source.suffix == '.mm' else []
    result = run(CLANGXX, *FLAGS, *objective_c, '-MD', '-MF', target.with_suffix('.d'), '-c', source, '-o', target)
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
    result = run(CLANGXX, TARGET, '-dynamiclib', '-Wl,-dead_strip', '-Wl,-install_name,@rpath/libjustvk.dylib',
                 *(target for target, _ in results), '-framework', 'Foundation', '-framework', 'QuartzCore', '-o', LIBRARY)
    if result.returncode:
        sys.exit(result.stderr)
    print(f'{len(results)} sources, {LIBRARY.stat().st_size / 1e6:.1f} MB')


if __name__ == '__main__':
    main()
