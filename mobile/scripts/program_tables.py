"""The larger tables that the game's source has out of the PC version's program: ready-made materials with their shaders, small
textures, the particles' colours and noise. They aren't in this source. There each of them is an #include of a file that this
makes out of the builder's own PC program: build/gen/program_tables/<name>.inc.

program_tables.txt says of each: its name, where it is in the program, how many bytes it has, what these are (u8, u32 or f32),
and its CRC-32.

usage: python scripts/program_tables.py     (build_guest.py does so by itself)
"""
import pathlib
import struct
import sys
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import paths  # noqa: E402
from common import BUILD, write_if_changed  # noqa: E402

LIST = pathlib.Path(__file__).with_suffix('.txt')
OUT = BUILD / 'gen/program_tables'
KINDS = {'u8': ('B', '0x%02X', 16), 'u32': ('<I', '0x%08X', 8), 'f32': ('<f', '%.9g', 8)}  # how to read and write one, how many on a line


def tables():
    for line in LIST.read_text(encoding='utf-8').splitlines():
        if line and not line.startswith('#'):
            name, start, size, kind, checksum = line.split()
            yield name, int(start), int(size), kind, int(checksum, 16)


def main():
    program = paths.pc_program().read_bytes()
    for name, start, size, kind, checksum in tables():
        data = program[start:start + size]
        if zlib.crc32(data) != checksum:
            sys.exit(f'STOPPED: {name} is not where it should be in this PC program')
        code, form, on_a_line = KINDS[kind]
        numbers = [form % number for number, in struct.iter_unpack(code, data)]
        lines = (', '.join(numbers[i:i + on_a_line]) for i in range(0, len(numbers), on_a_line))
        write_if_changed(OUT / f'{name}.inc', ',\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
