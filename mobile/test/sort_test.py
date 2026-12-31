"""Checks that the game's qsort (guest/src/runtime/sort.h) puts items that compare equal in the same order as Visual C++'s.

Windows' own C library (ucrtbase.dll) sorts some thousands of lists with many equal keys here; the test program then sorts
them on the device and has to come to the same order.

usage: python test/sort_test.py
"""
import ctypes
import pathlib
import random
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'scripts'))
from common import BUILD, CLANGXX, run  # noqa: E402  (it tells where the rest is)
from device import SERIAL, ADB, adb  # noqa: E402

FOLDER = '/data/local/tmp/sasrt_test'
LISTS = 4000


class Item(ctypes.Structure):
    _fields_ = [('key', ctypes.c_int), ('number', ctypes.c_int)]


COMPARE = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(Item), ctypes.POINTER(Item))


def sorted_on_windows(keys):
    """For each place of the sorted list, which item came there."""
    items = (Item * len(keys))(*(Item(key, number) for number, key in enumerate(keys)))
    compare = COMPARE(lambda a, b: a.contents.key - b.contents.key)
    ctypes.CDLL('ucrtbase').qsort(items, len(keys), ctypes.sizeof(Item), compare)
    return [item.number for item in items]


def some_lists():
    chance = random.Random(2012)
    yield [5] * 10  # ten racers level: the battle arena
    yield [7, 7, 3, 7]
    for count in (1, 2, 8, 9, 16, 33, 100, 257):
        yield [0] * count
        yield list(range(count))
        yield list(range(count, 0, -1))
    while True:
        count = chance.choice((2, 3, 4, 5, 8, 9, 10, 12, 20, 40, 150))
        yield [chance.randrange(chance.choice((1, 2, 3, 5, count))) for _ in range(count)]


def main():
    lists = BUILD / 'sort_test.txt'
    with lists.open('w', newline='\n') as file:
        for _, keys in zip(range(LISTS), some_lists()):
            file.write(' '.join(map(str, keys)) + ' | ' + ' '.join(map(str, sorted_on_windows(keys))) + '\n')
    built = run(CLANGXX, '--target=x86_64-linux-android30', '-std=c++17', '-O2', '-Wall', '-static-libstdc++',
                PORT / 'test/sort_test.cpp', '-o', BUILD / 'sort_test')
    if built.returncode:
        sys.exit(built.stderr)
    adb('shell', f'mkdir -p {FOLDER}')
    adb('push', BUILD / 'sort_test', lists, f'{FOLDER}/')
    result = subprocess.run([str(ADB), '-s', SERIAL, 'shell', f'chmod 755 {FOLDER}/sort_test; {FOLDER}/sort_test < {FOLDER}/sort_test.txt'],
                            capture_output=True, text=True, stdin=subprocess.DEVNULL)
    print(result.stdout.strip())
    print('all right' if result.returncode == 0 else 'WRONG')
    sys.exit(result.returncode)


if __name__ == '__main__':
    main()
