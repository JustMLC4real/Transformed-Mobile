"""Checks what takes the place of the newer processor instructions on an older processor (host/image/old_processor.cpp):
each kind that is in the game's code now, and some that aren't, run on the device next to their replacement.

usage: python test/old_processor_test.py
"""
import pathlib
import struct
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path[:0] = [str(PORT / 'scripts'), str(PORT / 'dev')]
from common import BUILD, CLANGXX, run  # noqa: E402  (in scripts/)
from device import SERIAL, ADB, adb  # noqa: E402  (in dev/)

FOLDER = '/data/local/tmp/sasrt_test'
SEGMENT = 1
HIGHEST = 28  # registers above it, and 18, have a fixed task: the test doesn't fill them


def code_of_the_game():
    """The words of the image's section with code."""
    image = (BUILD / 'game.macho').read_bytes()
    commands = struct.unpack_from('<7I', image)[4]
    at = 28
    for _ in range(commands):
        kind, size = struct.unpack_from('<2I', image, at)
        if kind == SEGMENT:
            for section in range(at + 56, at + 56 + 68 * struct.unpack_from('<I', image, at + 48)[0], 68):
                if image[section:section + 16].rstrip(b'\0') == b'__text':
                    _, length, start = struct.unpack_from('<3I', image, section + 32)
                    return struct.unpack_from(f'<{length // 4}I', image, start)
        at += size
    sys.exit('no code in the image')


def is_new(word):
    return word & 0x3FA07C00 == 0x08A07C00 or word & 0x3F200C00 == 0x38200000


def can_be_run(word):
    return all(number == 31 or number <= HIGHEST and number != 18
               for number in (word & 31, word >> 5 & 31, word >> 16 & 31))


def others():
    """All kinds for both sizes, also from the stack pointer and with a result that nobody wants."""
    for size in (2, 3):
        for operand, address, result in ((1, 31, 2), (0, 1, 2), (3, 2, 3), (31, 0, 1), (5, 4, 31), (6, 7, 7)):
            registers = operand << 16 | address << 5 | result
            for change in (0, 1, 2, 3, 8):
                yield size << 30 | 0x38E00000 | change << 12 | registers
            yield size << 30 | 0x08E0FC00 | registers


def main():
    found = [word for word in code_of_the_game() if is_new(word)]
    words = sorted({*filter(can_be_run, found), *others()})
    print(f'{len(found)} in the game, {len(words)} different ones to run, '
          f'{sum(not can_be_run(word) for word in found)} left out')
    listed = BUILD / 'old_processor_test.txt'
    listed.write_text('\n'.join(f'{word:08x}' for word in words) + '\n', newline='\n')
    program = BUILD / 'old_processor_test'
    built = run(CLANGXX, '--target=aarch64-linux-android30', '-std=c++20', '-O1', '-Wall', '-static-libstdc++',
                '-march=armv8.1-a', '-I', PORT / 'host', PORT / 'test/old_processor_test.cpp',
                PORT / 'host/image/old_processor.cpp', '-o', program)
    if built.returncode:
        sys.exit(built.stderr)
    adb('shell', f'mkdir -p {FOLDER}')
    adb('push', program, listed, f'{FOLDER}/')
    result = subprocess.run([str(ADB), '-s', SERIAL, 'shell',
                             f'chmod 755 {FOLDER}/{program.name}; {FOLDER}/{program.name} < {FOLDER}/{listed.name}'],
                            capture_output=True, text=True, stdin=subprocess.DEVNULL)
    print((result.stdout + result.stderr).strip()[-2000:])
    print('all right' if result.returncode == 0 else 'WRONG')
    sys.exit(result.returncode)


if __name__ == '__main__':
    main()
