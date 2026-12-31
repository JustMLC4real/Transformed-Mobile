"""Builds the host (host/) for iOS: the app's program (scripts/build_app_ios.py makes the app of it), and the one that runs the
game without the app (dev/run_simulator.py).

usage: SASRT_PLATFORM=ios python3 scripts/build_host_ios.py     (or ios-simulator)
"""
import concurrent.futures
import json
import re
import sys

import art_names
import gen_d3d9
import menu_words
from build_dxvk import is_up_to_date
from build_host import JXRLIB, LIBARCHIVE, LIBLZMA, jxrlib_sources, library_flags
from common import BUILD, CLANG, CLANGXX, IS_IOS, IS_SIMULATOR, PORT, TARGET, WORKERS, include, run, write_text

HOST = PORT / 'host'
OUT = BUILD / 'host'
DXVK_HEADERS = PORT / 'third_party/dxvk/include/native'

SHARED = ('.', 'chip', 'crt', 'd3d9', 'image', 'movie', 'sound', 'windows')  # the folders of host/
ONLY_IN_THE_APP = ('ios', 'ios/files', 'ios/launcher', 'ios/menu', 'art')
# Of the Android app's own part (host/app) those that iOS has as well.
OF_ANDROIDS_APP = [HOST / 'app' / f'{name}.cpp' for name in ('device_test', 'picture_check', 'play_watch')]
ONLY_IN_THE_PROGRAM = ('shell',)
APP_PROGRAM = OUT / 'TransformedMobile'
# Of these the app has its own on iOS, or it needs none.
NOT_FOR_IOS = re.compile(r'_android$|^bare_driver$|^jni$')
# What the image asks for and nothing may give: the insides of the game's own movie player, which never runs (host/movie).
NOT_MADE = re.compile(r'(DCT_|mpvcdec_|mpvidct_|mpvlib_|mpvmc_|mpvsl_)\w+')

FLAGS = [TARGET, '-std=c++17', '-O2', '-g1', f'-ffile-prefix-map={PORT}=.', '-fno-strict-aliasing', '-Wall',
         '-Wno-return-type-c-linkage', '-Wno-unused-function', '-Wno-unknown-pragmas', '-Wno-switch', '-Wno-deprecated-declarations',
         *include(HOST, HOST / 'ios', BUILD / 'gen'), *include(DXVK_HEADERS / 'directx', DXVK_HEADERS / 'windows', option='-isystem')]
if IS_SIMULATOR:
    FLAGS += ['-msse4.2']
FRAMEWORKS = [part for name in ('AVFoundation', 'AudioToolbox', 'CoreGraphics', 'CoreHaptics', 'CoreMotion', 'CoreText', 'Foundation',
                                   'GameController', 'Metal', 'QuartzCore', 'UIKit', 'UniformTypeIdentifiers')
              for part in ('-framework', name)]


# As in build_host.py, so that the pictures become the same on every device.
JXR_FLAGS = ['-D__ANSI__', '-DDISABLE_PERF_MEASUREMENT', *include(JXRLIB / 'image/sys', JXRLIB / 'common/include')]
ART_FLAGS = [*JXR_FLAGS, '-ffp-contract=off']
LIBRARY_FLAGS = [TARGET, '-O2', '-w', f'-ffile-prefix-map={PORT}=.']


def object_file(source):
    """All in one folder, so the name begins with the source's own folder: sound/objects.cpp gives sound_objects.o."""
    return OUT / f'{source.parent.name}_{source.stem}.o'


def sources_in(folders):
    found = [source for folder in folders for source in sorted((HOST / folder).iterdir()) if source.suffix in ('.cpp', '.mm')]
    return [source for source in found if not NOT_FOR_IOS.search(source.stem)]


def library_sources():
    return [*jxrlib_sources(), *sorted(LIBARCHIVE.glob('*.c')), *sorted(LIBLZMA.rglob('*.c'))]


def own_flags(source):
    if source.parent.name == 'art':
        return ART_FLAGS
    return [*(['-fobjc-arc'] if source.suffix == '.mm' else []), *(include(LIBARCHIVE) if source.stem == 'archive_reader' else [])]


def compile_source(source):
    target = object_file(source)
    if is_up_to_date(target):
        return source, 0, ''
    if source.suffix == '.c':
        result = run(CLANG, *LIBRARY_FLAGS, *library_flags(source), '-MD', '-c', source, '-o', target)
    else:
        result = run(CLANGXX, *FLAGS, *own_flags(source), '-MD', '-c', source, '-o', target)
    if result.returncode:
        target.unlink(missing_ok=True)
    return source, result.returncode, result.stderr


def link(program, sources):
    result = run(CLANGXX, TARGET, *map(object_file, sources), *FRAMEWORKS, '-lz', '-Wl,-dead_strip',
                 '-Wl,-rpath,@executable_path/Frameworks', '-o', program)
    print(result.stderr or f'{program.name} linked, {len(sources)} files')
    return result.returncode == 0


def missing_functions(program):
    """What the game asks for (link_guest_ios.py lists it) and the host doesn't have; in the game such a call gives 0."""
    wanted = BUILD / 'undefined.txt'
    if not wanted.exists():
        return []
    names = set(re.findall(rb'(?<=\0)\w+(?=\0)', program.read_bytes()))
    return [name for name in wanted.read_text().split() if name.encode() not in names and not NOT_MADE.fullmatch(name)]


def main():
    if not IS_IOS:
        sys.exit(__doc__)
    art_names.main()
    gen_d3d9.main()
    menu_words.main()
    release = json.loads((PORT / 'release.json').read_text(encoding='utf-8'))
    write_text(BUILD / 'gen/github.inl', f'const char* const kGitHub = "{release["github"]}";\n')
    OUT.mkdir(parents=True, exist_ok=True)
    shared, only_app, only_program = (sources_in(folders) for folders in (SHARED, ONLY_IN_THE_APP, ONLY_IN_THE_PROGRAM))
    only_app += [*OF_ANDROIDS_APP, *library_sources()]
    sources = [*shared, *only_app, *only_program]
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        results = list(pool.map(compile_source, sources))
    for source, _, messages in results:
        if messages:
            print(f'--- {source.name}\n{messages[:6000]}')
    if any(code for _, code, _ in results):
        sys.exit(1)
    app_linked = link(APP_PROGRAM, [*shared, *only_app])
    program_linked = link(OUT / 'sasrt', [*shared, *only_program])
    if not (app_linked and program_linked):
        sys.exit(1)
    if missing := missing_functions(APP_PROGRAM):
        sys.exit('THE GAME ASKS FOR FUNCTIONS THAT THE HOST DOES NOT HAVE: ' + ' '.join(missing))


if __name__ == '__main__':
    main()
