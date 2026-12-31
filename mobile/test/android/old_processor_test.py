"""Runs the game as on a processor without the newer instructions for threads (ARMv8.0, such as a Snapdragon 680's).

The compiler puts a choice before each of those: `cbz w16`, to the old way when the processor lacks them. In copies of the
programs that choice always goes the old way, and the new instruction itself stops the game. Also looks whether there is
any other instruction that such a processor doesn't know. To see that the copies do stop at a new instruction, they are
run with the choice left as it is too: on a processor that has them the game then has to stop.

usage: python test/android/old_processor_test.py
"""
import pathlib
import re
import struct
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, CLANG, run  # noqa: E402  (it tells where the rest is)
import bare_game  # noqa: E402
from device import shell  # noqa: E402
from phones import RACE  # noqa: E402

WORK = BUILD / 'old_processor'
OBJDUMP = CLANG.with_name('llvm-objdump' + CLANG.suffix)
CHOICE, STOP = 'cbz\tw16, 0x', 0xD4200000 | 0xBAD << 5  # brk
TAGS_THE_STACK = 0xD9200908  # in the NDK's unwinder, only for functions that are compiled with memory tags; ours aren't
SECONDS, FEWEST_FRAMES = 60, 200


def is_new(word):
    """Compare and swap, swap, and load with a change (add, clear and so on)."""
    return word & 0x3FA07C00 == 0x08A07C00 or word & 0x3F200C00 == 0x38200000


def instructions(path):
    """(address, word, text) of each, as far as a processor of ARMv8.0 knows them."""
    said = run(OBJDUMP, '-d', '--mattr=-lse,-crc,-rdm,-dotprod,-fullfp16,-rcpc', path, encoding='utf-8')
    if said.returncode:
        sys.exit(said.stderr)
    return [(int(at, 16), int(word, 16), text)
            for at, word, text in re.findall(r'^ *([0-9a-f]+): ([0-9a-f]{8}) +\t(.*)$', said.stdout, flags=re.M)]


def place_in_file(data, address):
    """Of code, in an ELF file."""
    start, size, count = struct.unpack_from('<Q', data, 32)[0], *struct.unpack_from('<HH', data, 54)
    for at in range(start, start + size * count, size):
        kind, _, offset, begin, _, length = struct.unpack_from('<IIQQQQ', data, at)
        if kind == 1 and begin <= address < begin + length:
            return address - begin + offset
    sys.exit(f'{address:x} is in no part of the file')


def change(path, folder, always_old):
    """Writes the copy; how many new instructions it had, and what is wrong with them."""
    data, code, wrong, count = bytearray(path.read_bytes()), instructions(path), [], 0
    for i, (address, word, text) in enumerate(code):
        if word == TAGS_THE_STACK:
            struct.pack_into('<I', data, place_in_file(data, address), STOP)  # to be seen when it is met after all
            continue
        if not is_new(word):
            if '<unknown>' in text and word:
                wrong.append(f'{path.name}: {address:x} is {word:08x}, which an old processor does not know')
            continue
        count += 1
        choice = next((entry for entry in code[i - 1:max(i - 4, 0):-1] if entry[2].startswith(CHOICE)), None)
        if choice is None:
            wrong.append(f'{path.name}: no choice before {address:x}')
            continue
        struct.pack_into('<I', data, place_in_file(data, address), STOP)
        if always_old:
            distance = choice[1] >> 5 & 0x7FFFF  # forward, to the old way
            struct.pack_into('<I', data, place_in_file(data, choice[0]), 0x14000000 | distance)
    folder.mkdir(parents=True, exist_ok=True)
    (folder / path.name).write_bytes(data)
    return count, wrong


def play(folder):
    bare_game.PROGRAM = [folder / path.name for path in PROGRAM]
    bare_game.prepare()
    log = bare_game.start(RACE, SECONDS)
    (folder / 'run.log').write_text(log, encoding='utf-8')
    frames = re.findall(r'frames: (\d+)', log)
    return int(frames[-1]) if frames else 0, [line.strip()[:160] for line in log.splitlines() if 'CRASH' in line]


PROGRAM = bare_game.PROGRAM


def main():
    wrong = []
    for path in PROGRAM:
        count, found = change(path, WORK / 'old', True)
        change(path, WORK / 'control', False)
        print(f'{path.name}: {count} new instructions, each after a choice' if not found else '\n'.join(found[:5]))
        wrong += found
    has_new = 'atomics' in shell('cat /proc/cpuinfo')
    frames, crashes = play(WORK / 'old')
    print(f'as on an old processor: {frames} frames', *crashes)
    if frames < FEWEST_FRAMES or crashes:
        wrong.append('the game does not run on an old processor')
    if has_new:
        frames, crashes = play(WORK / 'control')
        print(f'with the new instructions stopped but still chosen: {frames} frames', *crashes)
        if frames >= FEWEST_FRAMES:
            wrong.append('the new instructions are never met: this proves nothing')
    else:
        print('this processor lacks the new instructions itself')
    bare_game.tidy()
    print('\n'.join(wrong) or 'all right')
    sys.exit(1 if wrong else 0)


if __name__ == '__main__':
    main()
