"""The two keys that the game's files are scrambled with. Neither is in this source, nor in the app: the host takes them out of
the player's own PC program before the game starts (host/image/program_keys.cpp). Here is only where they are in it.

Made: build/gen/program_keys.h, with the same for the host.

usage: python scripts/program_keys.py     (checks the places against the builder's own PC program)
"""
import re
import sys
import typing
import zlib

import paths
from common import BUILD, write_if_changed


class Place(typing.NamedTuple):
    start: int
    size: int
    sum: int  # CRC-32


PLACES = {'Pack': Place(6659152, 1024, 0x1326ad1c),  # of the lists of the packs (.toc)
          'Database': Place(7767232, 16, 0xa38a9f5f)}  # of the .zat and .zml files
SHORTEST = 32  # so many bytes of a key are as bad as all of it
TROPHIES = re.compile(rb'NPWR\d{5}')  # the name of a game on the PlayStation's network


def key(name):
    place = PLACES[name]
    found = paths.pc_program().read_bytes()[place.start:place.start + place.size]
    if zlib.crc32(found) != place.sum:
        sys.exit(f'STOPPED: the key {name} is not where it should be in this PC program')
    return found


def in_files(files):
    """Which of these files, {name: contents}, have a key or a piece of one, or a name of the PlayStation's network."""
    pieces = {(name, whole[start:start + SHORTEST]) for name, whole in ((name, key(name)) for name in PLACES)
              for start in range(0, len(whole), SHORTEST)}
    wrong = {f'has the key {name}: {file}' for file, data in files.items() for name, piece in pieces if piece in data}
    wrong |= {f"has a name of the PlayStation's network: {file}" for file, data in files.items() if TROPHIES.search(data)}
    return sorted(wrong)


def main():
    for name in PLACES:
        key(name)
    lines = ''.join(f'const ProgramKey k{name}Key = {{{place.start}, {place.size}, {place.sum}u}};\n' for name, place in PLACES.items())
    write_if_changed(BUILD / 'gen/program_keys.h', f'''// made by program_keys.py: where the game's keys are in the player's PC program
#pragma once
#include <cstdint>

struct ProgramKey
{{
	int64_t start;
	uint32_t size, sum; // (CRC-32)
}};

{lines}''')


if __name__ == '__main__':
    main()
