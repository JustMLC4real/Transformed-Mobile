"""Links the game's objects to one library for iOS, game.dylib, with a list of what the host has to provide in it. It does
what link_guest.py does for Android, with Apple's linker.

Also made: game.dylib.map, the names of the functions for crash reports, and undefined.txt, what the host has to provide.

usage: SASRT_PLATFORM=ios python3 scripts/ios/link_guest_ios.py     (or ios-simulator)
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, CLANGXX, IS_IOS, IS_SIMULATOR, TARGET, run, write_text, xcode  # noqa: E402
from build_guest import OUT, object_file, sources  # noqa: E402
from hold_constructors import SECTION, SEGMENT  # noqa: E402

IMAGE = BUILD / 'game.dylib'
WITH_NAMES = BUILD / 'game_with_names.dylib'

# iOS has these too, but the host's are wanted: they take the names of files that Windows would, and Visual C++'s clock; and give
# the game a heap of its own, which goes when it ends (host/image/game_memory.cpp).
FROM_HOST_ANYWAY = ('fopen', 'remove', 'rename', 'clock', 'malloc', 'calloc', 'posix_memalign')

# What take_out_ios.py empties has to be put back in the memory, and iOS lets nobody write where the program itself is.
TO_VARIABLES = [f'-Wl,-rename_section,__TEXT,{section},__DATA,{renamed}'
                for section, renamed in (('__const', '__tables'), ('__cstring', '__texts'), ('__ustring', '__wide_texts'))]
# What the game has of the C++ library itself stays its own, and isn't exchanged for iOS' (guest/src/runtime/strings_ios.cpp).
OWN_LIBRARY = '-Wl,-unexported_symbol,__ZNSt3__1*'
FLAGS = [TARGET, '-dynamiclib', '-Wl,-dead_strip', '-Wl,-install_name,@rpath/game.dylib', OWN_LIBRARY, *TO_VARIABLES, '-lz']


def ends_of_list():
    """The names that guest/src/runtime/game_image.cpp has for the ends of the list of constructors, and the linker's own."""
    section = f'{SEGMENT.decode()}${SECTION.decode()}'
    return [f'-Wl,-alias,section$start${section},_g_firstConstructor', f'-Wl,-alias,section$end${section},_g_lastConstructor']


def link(objects, target, *options):
    object_list = OUT / 'link.rsp'
    write_text(object_list, '\n'.join(str(path) for path in objects))
    return run(CLANGXX, *FLAGS, *options, f'-Wl,-filelist,{object_list}', '-o', target)


def wanted_from_host(objects):
    """What the linker finds nowhere, neither in the game nor in iOS."""
    result = link(objects, OUT / 'trial.dylib')
    missing = set(re.findall(r'^\s+"([^"]+)", referenced from:', result.stderr, re.M))
    if not missing:
        sys.exit(result.stderr[:4000] or 'The game wants nothing of the host: something is wrong')
    unexpected = [name for name in missing if not name.startswith('_')]
    if unexpected:
        sys.exit('Nobody has: ' + ', '.join(sorted(unexpected)[:40]))
    names = {name[1:] for name in missing} - {'g_importNames', 'g_importPlaces', 'g_firstConstructor', 'g_lastConstructor'}
    return sorted(names | set(FROM_HOST_ANYWAY))


def jump(number):
    """The instructions that go on to the function in that place of g_importPlaces."""
    if IS_SIMULATOR:
        return [f'jmpq *_g_importPlaces+{number * 8}(%rip)']
    return [f'adrp x16, _g_importPlaces@PAGE + {number * 8}', f'ldr x16, [x16, _g_importPlaces@PAGEOFF + {number * 8}]', 'br x16']


def make_imports(names):
    """A small function for each that the host has to provide, which goes on to where the host's is; and the lists of them."""
    lines = ['.text']
    for number, name in enumerate(names):
        lines += [f'.globl _{name}', f'.private_extern _{name}', '.p2align 2', f'_{name}:', *jump(number)]
    lines += ['.cstring'] + [f'Lname{number}: .asciz "{name}"' for number, name in enumerate(names)]
    lines += ['.section __DATA,__const', '.globl _g_importNames', '.private_extern _g_importNames', '.p2align 3', '_g_importNames:']
    lines += [f'.quad Lname{number}' for number in range(len(names))] + ['.quad 0']
    lines += ['.globl _g_importPlaces', '.private_extern _g_importPlaces', f'.zerofill __DATA,__bss,_g_importPlaces,{len(names) * 8},3',
              '.subsections_via_symbols']
    source, target = OUT / 'imports.s', OUT / 'imports.o'
    write_text(source, '\n'.join(lines) + '\n')
    result = run(CLANGXX, TARGET, '-c', source, '-o', target)
    if result.returncode:
        sys.exit(result.stderr[:2000])
    return target


def write_function_names():
    """Each function's place and size in the library, and its name. (A size isn't in the library: it is up to the next.)"""
    listed = run(xcode('-f', 'nm'), '--defined-only', '--numeric-sort', WITH_NAMES).stdout
    functions = re.findall(r'^([0-9a-f]{16}) [tT] _(.*)$', listed, re.M)
    places = [int(place, 16) for place, _ in functions]
    ends = [*places[1:], places[-1] + 4]
    write_text(BUILD / 'game.dylib.map', '\n'.join(f'{place:x} {end - place:x} {name[:300]}'
                                                   for place, end, (_, name) in zip(places, ends, functions)))


def main():
    if not IS_IOS:
        sys.exit(__doc__)
    listed = [object_file(source) for source in sources()]
    if missing := [path.stem for path in listed if not path.exists()]:
        sys.exit(f'Not compiled (scripts/build_guest.py): {len(missing)}, such as ' + ', '.join(missing[:10]))
    wanted = wanted_from_host(listed)
    write_text(BUILD / 'undefined.txt', '\n'.join(wanted))
    result = link([*listed, make_imports(wanted)], WITH_NAMES, *ends_of_list())
    write_text(BUILD / 'link.log', result.stdout + result.stderr)
    if result.returncode:
        sys.exit(result.stderr[:4000])
    write_function_names()
    run(xcode('-f', 'strip'), '-x', '-o', IMAGE, WITH_NAMES, check=True)
    print(f'{len(listed)} objects, {IMAGE.stat().st_size / 1e6:.1f} MB library, {len(wanted)} functions wanted from the host')


if __name__ == '__main__':
    main()
