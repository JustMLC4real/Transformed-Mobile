"""Tells what a track's list of things to see hides although it is in sight (guest/include/SlAlwaysDrawn.h), from the
pictures of parity.py. In those everything that the list hides has a number, and each picture has the things with one
of the number's bits; so the pictures that a pixel changes in are the number of what belongs there.

usage: python dev/android/parity.py <name> --ways 0,64 --moments ... SART_PARITY_FIND=1 SART_PARITY_SETTLE=3
       python dev/android/missing.py <name> [<track>, such as 0_0, ...]
Prints per track what is missing, the most pixels first: its line for SlAlwaysDrawn.cpp, how many pixels it has at most
and at which moments. Made: <track>/missing.png, the worst moments: with the list, and all of it with the missing in red.
"""
import collections
import re
import subprocess
import sys

import numpy

from parity import BUILD, read_picture

SEEN = 16          # the least difference of a colour, of 255
FEWEST_PIXELS = 40  # of one thing in one picture, of the 640x360
ALL = 64           # the way without the list; 32 and 96: with and without it once more
MOST_SHOWN = 8


def differ(a, b):
    return numpy.abs(a - b).max(axis=2)


def numbers_in(folder, moment):
    """The two pictures of a moment, and for each pixel the number of what is missing there (-1: nothing)."""
    def picture(way):
        return read_picture(folder / f'{moment}_{way}.bmp')

    listed, whole = picture(0), picture(ALL)
    halves = sorted(int(path.stem.split('_')[1]) >> 8 for path in folder.glob(f'{moment}_*.bmp') if int(path.stem.split('_')[1]) > 255)
    if not halves or not (folder / f'{moment}_96.bmp').exists():
        return listed, whole, numpy.full(listed.shape[:2], -1)
    size = differ(listed, whole)
    known = (size > SEEN) & (differ(listed, picture(32)) < SEEN / 2) & (differ(whole, picture(96)) < SEEN / 2)
    numbers = numpy.zeros(size.shape, int)
    for half in halves:
        drawn = picture(ALL | half << 8)
        to_listed, to_whole = differ(drawn, listed), differ(drawn, whole)
        numbers |= (to_whole < to_listed).astype(int) << (half - 1)
        known &= numpy.minimum(to_listed, to_whole) < size / 4
    return listed, whole, numpy.where(known, numbers, -1)


def main():
    run = BUILD / 'parity' / sys.argv[1]
    for folder in sorted(path for path in run.iterdir() if path.is_dir() and path.name in (sys.argv[2:] or [path.name])):
        log = (folder / 'run.log').read_text(encoding='utf-8', errors='replace')
        things = {int(n): thing for n, *thing in re.findall(r'hidden: (\d+) is (\w+) (\w+) (\w+) (\d+)', log)}
        found, shown = collections.defaultdict(list), []
        for moment in sorted(int(path.stem.split('_')[0]) for path in folder.glob('*_96.bmp')):
            listed, whole, numbers = numbers_in(folder, moment)
            kinds, counts = numpy.unique(numbers[numbers >= 0], return_counts=True)
            kinds = {int(kind): int(count) for kind, count in zip(kinds, counts) if count >= FEWEST_PIXELS and int(kind) in things}
            for kind, count in kinds.items():
                found[kind].append((moment, count))
            marked = numpy.isin(numbers, list(kinds))
            red = whole.copy()
            red[marked] = red[marked] // 2 + numpy.array([127, 0, 0])
            shown.append((int(marked.sum()), moment, numpy.vstack([listed, red]).astype(numpy.uint8)))
        print(f'{folder.name}: {len(found)} things')
        for kind, places in sorted(found.items(), key=lambda entry: -max(count for _, count in entry[1])):
            track, model, command, number = things[kind]
            model = 'kObject' if model == 'ffffffff' else f'0x{model}'
            print(f'  {{0x{track}, {model}, 0x{command}, {number}}}  {max(count for _, count in places)} pixels, at',
                  ' '.join(f'{moment}:{count}' for moment, count in places))
        worst = sorted(sorted(shown, key=lambda entry: -entry[0])[:MOST_SHOWN], key=lambda entry: entry[1])
        tiles = [tile for _, _, tile in worst]
        if tiles:
            tiles += [numpy.zeros_like(tiles[0])] * (-len(tiles) % 4)
            sheet = numpy.vstack([numpy.hstack(tiles[i:i + 4]) for i in range(0, len(tiles), 4)])
            subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{sheet.shape[1]}x{sheet.shape[0]}',
                            '-i', '-', '-vf', 'scale=2000:-2', str(folder / 'missing.png')], input=sheet.tobytes())


if __name__ == '__main__':
    main()
