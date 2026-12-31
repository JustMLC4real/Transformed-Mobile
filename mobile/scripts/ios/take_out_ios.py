"""Takes out of the iOS game.dylib every stretch that is, byte for byte, also in the PC version's program, as take_out.py does for
Android. There the app writes a whole library again on the device; iOS runs only what was signed, so here the host puts the
stretches back in the memory, before the game's first line runs (host/image/player_program.cpp).

Made: build_ios/ios/share_image/game.dylib, the library with those stretches empty, and holes.bin:
  how many there are (int32)
  the sha256 of the stretches, one after the other
  for each: its place in the memory, from the library's start, its place in the program and its length (int32 each)

The keys for the PlayStation's trophies are taken out for good: the game only copies them, and the PC version hasn't got them.

usage: SASRT_PLATFORM=ios python3 scripts/ios/take_out_ios.py
"""
import hashlib
import pathlib
import re
import struct
import sys
import typing

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, PORT, run  # noqa: E402  (it tells where the rest is)
import paths  # noqa: E402

LIBRARY = BUILD / 'game.dylib'
OUT = BUILD / 'share_image'
LEAST = 40  # shorter ones stay, as find_stretches.cpp has it


class Section(typing.NamedTuple):
    segment: str
    address: int
    size: int
    offset: int


def finder(source='find_stretches'):
    """The search is a program of its own (find_stretches.cpp), as it goes over every byte."""
    program, written = BUILD.parent / source, PORT / f'scripts/ios/{source}.cpp'
    if not program.exists() or program.stat().st_mtime < written.stat().st_mtime:
        run('xcrun', '--sdk', 'macosx', 'clang++', '-std=c++17', '-O2', written, '-o', program, check=True)
    return program


def stretches_in(file):
    """(place in the file, place in the PC version's program, length), but not in the linker's own lists at the end: numbers
    that go up one by one are also in the program by chance."""
    listed = run(finder(), file, paths.pc_program(), check=True).stdout
    found = [tuple(map(int, line.split())) for line in listed.splitlines()]
    lists_at = int(re.search(r'segname __LINKEDIT\n(?:.*\n){2}\s+fileoff (\d+)', run('otool', '-l', file, check=True).stdout)[1])
    return [stretch for stretch in found if stretch[0] < lists_at]


def sections(library):
    listed = run('otool', '-l', library, check=True).stdout
    found = re.findall(r'segname (\w+)\n\s+addr (\w+)\n\s+size (\w+)\n\s+offset (\d+)', listed)
    return [Section(segment, int(address, 16), int(size, 16), int(offset)) for segment, address, size, offset in found]


def place_in_memory(library_sections, at, length):
    for section in library_sections:
        if section.offset and section.offset <= at and at + length <= section.offset + section.size:
            assert section.segment == '__DATA', f'{length} bytes at {at:#x} are in {section.segment}, which nobody can write to'
            return at - section.offset + section.address
    raise AssertionError(f'{length} bytes at {at:#x} are in more than one part of the library, or in none')


def split(library_sections, stretch):
    """A stretch that goes on into the next part of the library becomes two."""
    at, in_program, length = stretch
    ends = [section.offset + section.size for section in library_sections if section.offset < at + length]
    for end in ends:
        if at < end < at + length:
            return [(at, in_program, end - at), *split(library_sections, (end, in_program + end - at, at + length - end))]
    return [stretch]


def empty_playstation_keys(library):
    """For each of the two sets of trophies a signature of 160 bytes and a passphrase of 128, after the set's name."""
    names = list(re.finditer(rb'NPWR\d{5}\0{3}', library))
    assert len(names) == 2, 'the keys for the PlayStation are not where they were'
    for name in names:
        library[name.end():name.end() + 160 + 128] = bytes(160 + 128)


def main():
    library, program = bytearray(LIBRARY.read_bytes()), paths.pc_program().read_bytes()
    parts = sections(LIBRARY)
    holes = [part for stretch in stretches_in(LIBRARY) for part in split(parts, stretch)]
    places = [place_in_memory(parts, at, length) for at, _, length in holes]
    for at, in_program, length in holes:
        assert library[at:at + length] == program[in_program:in_program + length]
        library[at:at + length] = bytes(length)
    empty_playstation_keys(library)
    taken = b''.join(program[at:at + length] for _, at, length in holes)
    OUT.mkdir(parents=True, exist_ok=True)
    emptied = OUT / 'game.dylib'
    emptied.write_bytes(library)
    (OUT / 'holes.bin').write_bytes(struct.pack('<i', len(holes)) + hashlib.sha256(taken).digest() + b''.join(
        struct.pack('<3i', place, at, length) for place, (_, at, length) in zip(places, holes)))
    run('codesign', '--force', '--sign', '-', emptied, check=True)
    # (a short text beside an emptied stretch only seems longer by its zeroes)
    data = emptied.read_bytes()
    left = [at for at, _, length in stretches_in(emptied) if len(data[at:at + length].strip(b'\0')) >= LEAST]
    assert not left, f'{len(left)} stretches are still there'
    print(f'taken out of the library: {len(taken)} bytes in {len(holes)} stretches')


if __name__ == '__main__':
    main()
