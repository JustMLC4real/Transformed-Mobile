"""Builds DXVK's Direct3D 9 for Android (build/dxvk/libdxvk_d3d9.so) from the lists in its meson files.

usage: python scripts/build_dxvk.py [-i]     (-i: only what changed)
"""
import collections
import concurrent.futures
import os
import pathlib
import re
import sys
import time
import zlib

from common import ANDROID_TARGET, BUILD, CLANG, CLANGXX, NDK, PORT, WORKERS, include, run, write_if_changed

DXVK = PORT / 'third_party/dxvk'
TRANSLATOR = DXVK / 'subprojects/dxbc-spirv'
OUT = BUILD / 'dxvk'
GENERATED = OUT / 'gen'
OBJECTS = OUT / 'obj'
LIBRARY = OUT / 'libdxvk_d3d9.so'
ONLY_CHANGED = '-i' in sys.argv

HEADERS = include(
    GENERATED, PORT / 'host/dxvk', DXVK / 'include', DXVK / 'include/vulkan/include', DXVK / 'include/spirv/include',
    DXVK / 'include/native', DXVK / 'include/native/windows', DXVK / 'include/native/directx', DXVK / 'src', DXVK / 'src/d3d9',
    DXVK / 'src/dxvk', DXVK / 'src/dxvk/hud', TRANSLATOR, TRANSLATOR / 'submodules/spirv_headers/include', PORT / 'host')
FLAGS = [ANDROID_TARGET, '-O2', '-fPIC', '-ffunction-sections', '-fvisibility=hidden', '-DNDEBUG', '-DDXVK_WSI_ANDROID',
         '-DNOMINMAX', '-DDXBC_SPV_ENABLE_SM3', '-DDXBC_SPV_ENABLE_SPIRV', '-w', '-ferror-limit=15']


def listed(folder, suffixes):
    """The files of these kinds in a folder's meson.build, without those for Windows."""
    text = re.sub(r"if platform == 'windows'.*?endif", '', (folder / 'meson.build').read_text(), flags=re.S)
    return [folder / name for name in re.findall(rf"'([\w/]+\.(?:{suffixes}))'", text)]


def sources():
    files = [path for part in ('util', 'spirv', 'vulkan', 'dxvk', 'd3d9') for path in listed(DXVK / 'src' / part, 'cpp|c')]
    files += [DXVK / 'src/wsi/wsi_platform.cpp']
    files += [path for folder in ('dxvk', 'driver') for path in sorted((PORT / 'host' / folder).glob('*.cpp'))]
    return files + [path for path in listed(TRANSLATOR, 'cpp') if path.parent.name != 'dxbc']


def write_version():
    """The version holds a sum of the shader translator's sources: a device throws its stored programs away when that changes."""
    total = 0
    for path in sorted([DXVK / 'src/d3d9/d3d9_shader.cpp', *(TRANSLATOR / 'sm3').glob('*.cpp'),
                        *(TRANSLATOR / 'ir/passes').glob('*.cpp')]):
        total = zlib.crc32(path.read_bytes(), total)
    if write_if_changed(GENERATED / 'version.h', f'#pragma once\n#define DXVK_VERSION "v3.2.1-android-{total:08x}"\n'):
        for path in OBJECTS.glob('*'):
            if any(user in path.name for user in ('dxvk_shader_cache', 'dxvk_instance', 'hud_item')):
                path.unlink()
    write_if_changed(GENERATED / 'buildenv.h', '#pragma once\n#define DXVK_TARGET "aarch64"\n'
                                               '#define DXVK_COMPILER "clang"\n#define DXVK_COMPILER_VERSION "21"\n')


def compile_shader(source):
    """Returns what went wrong, or ''."""
    target = GENERATED / (source.stem + '.h')
    if ONLY_CHANGED and target.exists():
        return ''
    result = run(NDK / 'shader-tools/windows-x86_64/glslc.exe', '--target-env=vulkan1.3', '-mfmt=num', source, '-o', '-')
    if result.returncode:
        return f'{source.name}: {result.stderr[:400]}'
    target.write_text(f'#pragma once\n#include <cstdint>\nconst uint32_t {source.stem}[] = {{{result.stdout.strip()}}};\n')
    return ''


def is_up_to_date(target):
    """Whether the object is newer than everything it was made from, headers too (the compiler listed them in a .d file)."""
    listing = target.with_suffix('.d')
    if not target.exists() or not listing.exists():
        return False
    names = listing.read_text().split(': ', 1)[1].replace('\\\n', ' ')
    made = target.stat().st_mtime
    for name in re.findall(r'(?:\\ |[^\s\\]|\\(?=[^\s]))+', names):
        path = pathlib.Path(name.replace('\\ ', ' '))
        if not path.exists() or path.stat().st_mtime > made:
            return False
    return True


def compile_source(source):
    """Returns the source, its object and what the compiler had against it (None: nothing)."""
    target = OBJECTS / (re.sub(r'[\\/:]', '_', os.path.relpath(source, PORT)) + '.o')
    if ONLY_CHANGED and is_up_to_date(target):
        return source, target, None
    compiler = [CLANGXX, '-std=c++17'] if source.suffix == '.cpp' else [CLANG]
    result = run(*compiler, *FLAGS, *HEADERS, '-MMD', '-MF', target.with_suffix('.d'), '-c', source, '-o', target)
    if result.returncode == 0:
        return source, target, None
    target.unlink(missing_ok=True)
    return source, target, result.stderr


def link(objects):
    object_list = OUT / 'link.rsp'
    object_list.write_text('\n'.join(f'"{path.as_posix()}"' for path in objects))
    result = run(CLANGXX, ANDROID_TARGET, '-shared', '-static-libstdc++', '-Wl,--gc-sections', '-Wl,--no-undefined',
                 '-Wl,-z,max-page-size=16384', f'-Wl,--version-script={DXVK / "src/d3d9/d3d9.sym"}', '-Wl,--undefined-version',
                 f'@{object_list}', '-landroid', '-lnativewindow', '-lmediandk', '-llog', '-ldl', '-o', LIBRARY)
    print('link', result.returncode, result.stderr[:3000])
    if result.returncode:
        sys.exit(1)
    print(f'{LIBRARY.stat().st_size / 1e6:.1f} MB')


def main():
    started = time.time()
    OBJECTS.mkdir(parents=True, exist_ok=True)
    write_version()
    shaders = [path for part in ('dxvk', 'd3d9') for path in listed(DXVK / 'src' / part, 'vert|frag|comp')]
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        bad_shaders = [message for message in pool.map(compile_shader, shaders) if message]
        results = list(pool.map(compile_source, sources()))
    print(f'{len(shaders) - len(bad_shaders)}/{len(shaders)} shaders')
    print('\n'.join(bad_shaders))

    failed = {source: errors for source, _, errors in results if errors is not None}
    log = '\n'.join(f'##### {source}\n{errors}' for source, errors in failed.items())
    (OUT / 'errors.log').write_text(log, encoding='utf-8')
    print(f'{len(results) - len(failed)}/{len(results)} sources, {time.time() - started:.0f}s')
    counts = collections.Counter(message for errors in failed.values()
                                 for message in set(re.findall(r'(?:fatal )?error: (.*)', errors)))
    for message, count in counts.most_common(20):
        print(count, message[:170])
    if failed or bad_shaders:
        sys.exit(1)
    link([target for _, target, _ in results])


if __name__ == '__main__':
    main()
