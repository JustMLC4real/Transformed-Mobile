"""Builds the Android side of the port (host/ and android/native): the library of the app, and a program that runs the game
without the app.

usage: python scripts/android/build_host.py
"""
import concurrent.futures
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import ANDROID_TARGET, BUILD, CLANG, CLANGXX, PORT, WORKERS, include, run  # noqa: E402  (it tells where the rest is)
import art_names  # noqa: E402
import chip_programs  # noqa: E402
import gen_d3d9  # noqa: E402
import libraries  # noqa: E402
from libraries import ART_FLAGS, LIBARCHIVE, library_flags, library_sources  # noqa: E402

HOST = PORT / 'host'
OUT = BUILD / 'host'
DXVK_HEADERS = PORT / 'third_party/dxvk/include/native'
ADRENOTOOLS = HOST / 'libraries/adrenotools'
LINKER = ADRENOTOOLS / 'linkernsbypass'

SHARED = [HOST / name for name in ('.', 'chip', 'crt', 'd3d9', 'image', 'movie', 'online', 'sound', 'windows')]  # what both are made of
ONLY_IN_THE_APP = [PORT / 'android/native', HOST / 'app', HOST / 'art']
ONLY_IN_THE_PROGRAM = [HOST / 'shell']
ONLY_FOR_IOS = re.compile(r'_ios$')  # by the name of the file; for Android it is _android
# What the image asks for and nothing may give: the insides of the game's own movie player, which never runs (host/movie).
NOT_MADE = re.compile(r'(DCT_|mpvcdec_|mpvidct_|mpvlib_|mpvmc_|mpvsl_)\w+')

NO_BUILD_PATHS = f'-ffile-prefix-map={PORT}=.'  # where it was built is nobody's business
OWN_FLAGS = ['-std=c++17', '-O2', '-g1', '-fPIC', NO_BUILD_PATHS, '-fno-strict-aliasing', '-Wall', '-Wno-return-type-c-linkage',
             '-Wno-unused-function', '-Wno-unknown-pragmas', '-Wno-switch',
             *include(HOST, BUILD / 'gen'), *include(DXVK_HEADERS / 'directx', DXVK_HEADERS / 'windows', option='-isystem')]
LIBRARY_FLAGS = ['-O2', '-w', '-fPIC', '-fvisibility=hidden', NO_BUILD_PATHS]


def compile_adrenotools(source):
    """What loads a graphics driver of the player's own."""
    compiler, *standard = (CLANGXX, '-std=c++20') if source.suffix == '.cpp' else (CLANG,)
    result = run(compiler, ANDROID_TARGET, *LIBRARY_FLAGS, *standard, *include(ADRENOTOOLS / 'include', ADRENOTOOLS, LINKER),
                 '-c', source, '-o', object_file(source))
    return source, result.returncode, result.stderr


def link_hooks():
    """The two small libraries that take the place of functions of Android's while such a driver is loaded. They have to be
    apart, with just these names, and the second one's functions come before all others (-z global)."""
    shared = ('-shared', '-Wl,-z,max-page-size=16384', '-Wl,--no-undefined')
    first = [object_file(source) for source in (ADRENOTOOLS / 'src/hook/hook_impl.cpp', *LINKER.glob('*.cpp'))]
    commands = (
        (CLANGXX, *shared, '-static-libstdc++', '-Wl,--exclude-libs,ALL', '-Wl,-soname,libhook_impl.so', *first, '-llog', '-ldl',
         '-o', OUT / 'libhook_impl.so'),
        (CLANG, *shared, '-Wl,-z,global', '-Wl,-soname,libmain_hook.so', object_file(ADRENOTOOLS / 'src/hook/main_hook.c'),
         f'-L{OUT}', '-lhook_impl', '-o', OUT / 'libmain_hook.so'))
    for compiler, *arguments in commands:
        result = run(compiler, ANDROID_TARGET, *arguments)
        print(result.stderr or f'{arguments[-1].name} linked')
        if result.returncode:
            return False
    return True


def own_flags(source):
    if source.parent.name == 'art':
        return ART_FLAGS
    if source.name == 'archive.cpp':
        return include(LIBARCHIVE)
    if source.name == 'player_driver.cpp':
        return include(ADRENOTOOLS / 'include')
    return []


def object_file(source):
    """All in one folder, so the name begins with the source's own folder: sound/objects.cpp gives sound_objects.o."""
    return OUT / f'{source.parent.name}_{source.stem}.o'


def sources_in(folders):
    return [source for folder in folders for source in sorted(folder.glob('*.cpp')) if not ONLY_FOR_IOS.search(source.stem)]


def compile_own(source):
    result = run(CLANGXX, ANDROID_TARGET, *OWN_FLAGS, *own_flags(source), '-c', source, '-o', object_file(source))
    return source, result.returncode, result.stderr


def compile_library(source):
    """The libraries' sources hardly ever change: built again only when they or the scripts for them did."""
    target = object_file(source)
    newest = max(path.stat().st_mtime for path in (source, pathlib.Path(__file__), pathlib.Path(libraries.__file__)))
    if target.exists() and target.stat().st_mtime > newest:
        return source, 0, ''
    result = run(CLANG, ANDROID_TARGET, *LIBRARY_FLAGS, *library_flags(source), '-c', source, '-o', target)
    return source, result.returncode, result.stderr


def link(target, objects, *options):
    result = run(CLANGXX, ANDROID_TARGET, '-static-libstdc++', *options, *objects,
                 '-lz', '-ldl', '-lm', '-lmediandk', '-lnativewindow', '-laaudio', '-o', OUT / target)
    print(result.stderr or f'{target} linked')
    return result.returncode == 0


def missing_functions(library):
    """What the game asks for (link_guest.py lists it) and the host doesn't have; in the game such a call gives 0."""
    wanted = BUILD / 'undefined.txt'
    if not wanted.exists():
        return []
    names = set(re.findall(rb'(?<=\0)\w+(?=\0)', library.read_bytes()))
    return [name for name in wanted.read_text().split() if name.encode() not in names and not NOT_MADE.fullmatch(name)]


def main():
    art_names.main()
    gen_d3d9.main()
    chip_programs.main()
    OUT.mkdir(parents=True, exist_ok=True)
    shared, only_app, only_program = (sources_in(folders) for folders in (SHARED, ONLY_IN_THE_APP, ONLY_IN_THE_PROGRAM))
    own = [*shared, *only_app, *only_program]
    loader = [ADRENOTOOLS / 'src/driver.cpp', *LINKER.glob('*.cpp')]
    hooks = [*(ADRENOTOOLS / 'src/hook').glob('*.c*')]
    others = library_sources()

    failed = False
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        results = [*pool.map(compile_own, own), *pool.map(compile_library, others),
                   *pool.map(compile_adrenotools, [*loader, *hooks])]
    for source, code, messages in results:
        failed = failed or code != 0
        if messages:
            print(f'--- {source.name}\n{messages[:6000]}')
    if failed:
        sys.exit(1)
    print(len(own), 'files of the port and', len(others), 'of the libraries ok')

    program_linked = link('sasrt', map(object_file, [*shared, *only_program]))
    app_linked = link('libsasrt.so', map(object_file, [*shared, *only_app, *others, *loader]), '-shared',
                      '-Wl,-soname,libsasrt.so', '-Wl,-z,max-page-size=16384', '-Wl,--no-undefined', '-Wl,--exclude-libs,ALL', '-llog', '-landroid')
    if not (program_linked and app_linked and link_hooks()):
        sys.exit(1)
    if missing := missing_functions(OUT / 'libsasrt.so'):
        sys.exit('THE GAME ASKS FOR FUNCTIONS THAT THE HOST DOES NOT HAVE: ' + ' '.join(missing))


if __name__ == '__main__':
    main()
