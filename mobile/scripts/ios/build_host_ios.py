"""Builds the host (host/ and ios/native) for iOS: the app's program (build_app_ios.py makes the app of it), and the one that
runs the game without the app (dev/ios/run_simulator.py).

usage: SASRT_PLATFORM=ios python3 scripts/ios/build_host_ios.py     (or ios-simulator)
"""
import concurrent.futures
import json
import os
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import (BUILD, CLANG, CLANGXX, IS_IOS, IS_SIMULATOR, PORT, TARGET, WORKERS, include, is_up_to_date, run,  # noqa: E402
                    write_if_changed)
import art_names  # noqa: E402
import gen_d3d9  # noqa: E402
import menu_words  # noqa: E402
from libraries import ART_FLAGS, LIBARCHIVE, library_flags, library_sources  # noqa: E402

HOST = PORT / 'host'
NATIVE = PORT / 'ios/native'
OUT = BUILD / 'host'
DXVK_HEADERS = PORT / 'third_party/dxvk/include/native'

SHARED = [HOST / name for name in ('.', 'chip', 'crt', 'd3d9', 'image', 'movie', 'online', 'sound', 'windows')]
ONLY_IN_THE_APP = [NATIVE, *(NATIVE / name for name in ('files', 'launcher', 'menu', 'mods')), HOST / 'art', HOST / 'app']
ONLY_IN_THE_PROGRAM = [HOST / 'shell']
APP_PROGRAM = OUT / 'TransformedMobile'
NOT_FOR_IOS = re.compile(r'_android$')  # by the name of the file; for iOS it is _ios, or it needs none
# What the image asks for and nothing may give: the insides of the game's own movie player, which never runs (host/movie).
NOT_MADE = re.compile(r'(DCT_|mpvcdec_|mpvidct_|mpvlib_|mpvmc_|mpvsl_)\w+')

FLAGS = [TARGET, '-std=c++17', '-O2', '-g1', f'-ffile-prefix-map={PORT}=.', '-fno-strict-aliasing', '-Wall',
         '-Wno-return-type-c-linkage', '-Wno-unused-function', '-Wno-unknown-pragmas', '-Wno-switch', '-Wno-deprecated-declarations',
         *include(HOST, NATIVE, BUILD / 'gen'), *include(DXVK_HEADERS / 'directx', DXVK_HEADERS / 'windows', option='-isystem')]
if IS_SIMULATOR:
    FLAGS += ['-msse4.2']
FRAMEWORKS = [part for name in ('AVFoundation', 'AudioToolbox', 'CoreGraphics', 'CoreHaptics', 'CoreMotion', 'CoreText', 'Foundation',
                                   'GameController', 'ImageIO', 'Metal', 'QuartzCore', 'UIKit', 'UniformTypeIdentifiers')
              for part in ('-framework', name)]
LIBRARY_FLAGS = [TARGET, '-O2', '-w', f'-ffile-prefix-map={PORT}=.']


def object_file(source):
    """All in one folder, so the name begins with the source's own folder: sound/objects.cpp gives sound_objects.o."""
    return OUT / f'{source.parent.name}_{source.stem}.o'


def sources_in(folders):
    found = [source for folder in folders for source in sorted(folder.iterdir()) if source.suffix in ('.cpp', '.mm')]
    return [source for source in found if not NOT_FOR_IOS.search(source.stem)]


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


def write_builders(github):
    """What is the builder's own: where the app's versions are, and the server for racing together over the internet, or none."""
    server = PORT / 'online_server.txt'
    name = os.environ.get('SASRT_SERVER', server.read_text().strip() if server.exists() else '')
    write_if_changed(BUILD / 'gen/builders.inl', f'const char* const kGitHub = "{github}";\nconst char* const kServer = "{name}";\n')


def main():
    if not IS_IOS:
        sys.exit(__doc__)
    art_names.main()
    gen_d3d9.main()
    menu_words.main()
    release = json.loads((PORT / 'release.json').read_text(encoding='utf-8'))
    write_builders(release['github'])
    OUT.mkdir(parents=True, exist_ok=True)
    shared, only_app, only_program = (sources_in(folders) for folders in (SHARED, ONLY_IN_THE_APP, ONLY_IN_THE_PROGRAM))
    only_app += library_sources()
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
