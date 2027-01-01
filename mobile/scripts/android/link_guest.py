"""Links the game's objects to one library, build/game.so, with a list of what the host has to provide in it.
(For iOS that is scripts/ios/link_guest_ios.py.)

Also made: build/game.so.map, the names of the functions for crash reports, and build/undefined.txt, what the host has
to provide.

usage: python scripts/android/link_guest.py
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import ANDROID_TARGET, BUILD, CLANGXX, PORT, TOOLCHAIN, run  # noqa: E402  (it tells where the rest is)
from build_guest import OUT, object_file, sources  # noqa: E402

IMAGE = BUILD / 'game.so'
WITH_NAMES = BUILD / 'game_with_names.so'
SYSTEM_LIBRARIES = ('c', 'dl', 'm', 'z')
SYSTEM_FOLDER = TOOLCHAIN / 'sysroot/usr/lib/aarch64-linux-android/28'
NM = TOOLCHAIN / 'bin/llvm-nm.exe'

# Android has these too, but the host's are wanted: they take the names of files that Windows would, and Visual C++'s clock.
FROM_HOST_ANYWAY = {'fopen', 'remove', 'rename', 'clock'}

FLAGS = [ANDROID_TARGET, '-shared', '-static-libstdc++', '-Wl,-soname,game.so', '-Wl,--gc-sections', '-Wl,--exclude-libs,ALL',
         '-Wl,--no-dependent-libraries', '-Wl,-Bsymbolic', '-Wl,--pack-dyn-relocs=relr', '-Wl,--use-android-relr-tags',  # (as Android 9 knows them)
         '-Wl,-z,max-page-size=16384', '-Wl,--build-id=none', f'-Wl,-T,{PORT / "guest/constructors.ld"}']


def link(objects, target, *options):
    object_list = OUT / 'link.rsp'
    object_list.write_text('\n'.join(f'"{path.as_posix()}"' for path in objects))
    result = run(CLANGXX, *FLAGS, *options, f'@{object_list}', *(f'-l{name}' for name in SYSTEM_LIBRARIES), '-o', target)
    (BUILD / 'link.log').write_text(result.stdout + result.stderr)
    errors = re.findall(r'error: (.*)', result.stderr)
    if result.returncode:
        sys.exit(f'{len(errors)} errors\n' + '\n'.join(errors[:25]))


def names_in(*arguments):
    """The names that llvm-nm lists, without their versions."""
    return {line.split()[-1].split('@')[0] for line in run(NM, *arguments).stdout.splitlines() if line.strip()}


def wanted_from_host(objects):
    trial = OUT / 'trial.so'
    link(objects, trial, '-Wl,-z,undefs')
    of_system = set().union(*(names_in('-D', '--defined-only', SYSTEM_FOLDER / f'lib{name}.so') for name in SYSTEM_LIBRARIES))
    wanted = names_in('-D', '-u', trial)
    own_lists = {'g_importNames', 'g_importPlaces'}
    return sorted((wanted - of_system - own_lists) | (wanted & FROM_HOST_ANYWAY))


def make_imports(names):
    """A small function for each that the host has to provide, which goes on to where the host's is; and the lists of them."""
    lines = ['.text']
    for number, name in enumerate(names):
        lines += [f'.globl {name}', f'.hidden {name}', f'.type {name}, %function', '.p2align 2', f'{name}:',
                  f'adrp x16, g_importPlaces + {number * 8}',
                  f'ldr x16, [x16, #:lo12:g_importPlaces + {number * 8}]',
                  'br x16', f'.size {name}, . - {name}']
    lines += ['.section .rodata.imports, "a"']
    lines += [f'.Lname{number}: .asciz "{name}"' for number, name in enumerate(names)]
    lines += ['.section .data.rel.ro.imports, "aw"', '.globl g_importNames', '.hidden g_importNames', '.p2align 3', 'g_importNames:']
    lines += [f'.xword .Lname{number}' for number in range(len(names))] + ['.xword 0']
    lines += ['.bss', '.globl g_importPlaces', '.hidden g_importPlaces', '.p2align 3', 'g_importPlaces:', f'.zero {len(names) * 8}',
              '.section .note.GNU-stack, "", %progbits']
    source, target = OUT / 'imports.s', OUT / 'imports.o'
    source.write_text('\n'.join(lines) + '\n', newline='\n')
    result = run(CLANGXX, ANDROID_TARGET, '-c', source, '-o', target)
    if result.returncode:
        sys.exit(result.stderr[:2000])
    return target


def write_function_names():
    """Each function's place and size in the library, and its name."""
    listed = run(NM, '--defined-only', '--numeric-sort', '--print-size', WITH_NAMES).stdout
    functions = re.findall(r'^([0-9a-f]{16}) ([0-9a-f]{16}) [tTwW] (.*)$', listed, re.M)
    (BUILD / 'game.so.map').write_text('\n'.join(f'{int(place, 16):x} {int(size, 16):x} {name[:300]}' for place, size, name in functions),
                                       newline='\n')


def main():
    objects = [path for path in map(object_file, sources()) if path.exists()]
    wanted = wanted_from_host(objects)
    (BUILD / 'undefined.txt').write_text('\n'.join(wanted))
    of_the_game = [name for name in wanted if name.startswith('_Z')]  # (the host's are all plain C)
    if of_the_game:
        sys.exit('the game calls what it does not have: ' + ', '.join(of_the_game))
    link([*objects, make_imports(wanted)], WITH_NAMES, '-Wl,-z,defs')
    write_function_names()
    run(TOOLCHAIN / 'bin/llvm-strip.exe', '--strip-all', '-o', IMAGE, WITH_NAMES, check=True)
    print(len(objects), 'objects')
    print('0 errors')
    print(f'{IMAGE.stat().st_size / 1e6:.1f} MB library, {len(wanted)} functions wanted from the host')


if __name__ == '__main__':
    main()
