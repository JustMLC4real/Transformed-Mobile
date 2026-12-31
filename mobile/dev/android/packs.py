"""Reads the game's packs (<name>.toc with <name>.M00, .M01, ...) of the PC version or of the iOS version's .ipa.

usage: python dev/android/packs.py list <pc|ios> <pack> [part of a name]
       python dev/android/packs.py get <pc|ios> <pack> <file in it> <file to write>
"""
import pathlib
import re
import struct
import sys
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import RE_TRANSFORMED  # noqa: E402  (it tells where the rest is)
import paths  # noqa: E402

KEY_SOURCE = RE_TRANSFORMED / 'recon/ATG/SumoLibraries/Sdk/SlFile/Common/SlFileSystemPackFile.cpp'
HEAD_SIZE = 16
ENTRY = struct.Struct('<IIIIII')  # hash of the name, flags, part, offset, size, place of the name
IS_FOLDER = 1  # a flag; then offset and size are the first entry in it and how many there are
MOST_SHOWN = 60


def key():
    """The lists are made unreadable with the game's own table, each byte of it with its halves the other way round."""
    source = KEY_SOURCE.read_text(encoding='latin1')
    table = source[source.index('g_random[1024] ='):].split('{', 1)[1].split('}', 1)[0]
    values = [int(value) for value in re.findall(r'\d+', table)]
    return bytes((value << 4 & 0xff) | value >> 4 for value in values)


class Pack:
    def __init__(self, version, name):
        self.name = name
        self.archive = zipfile.ZipFile(paths.ipa()) if version == 'ios' else None
        mask = key()
        with self.open('.toc') as file:
            self.list = bytes(byte ^ mask[i % len(mask)] for i, byte in enumerate(file.read()))
        self.parts, self.entries, self.names = struct.unpack_from('<III', self.list, HEAD_SIZE)
        self.files = {}  # path: (part, offset, size)
        self.read_folder(0, '')

    def open(self, extension):
        if self.archive:
            return self.archive.open(paths.IPA_DATA + self.name + extension)
        return open(paths.pc() / (self.name + extension), 'rb')

    def read_folder(self, number, path):
        name_hash, flags, part, offset, size, name_place = ENTRY.unpack_from(self.list, self.entries + ENTRY.size * number)
        if number:  # the first one is the root
            path = f'{path}/{self.name_of(name_hash, name_place)}'.strip('/')
        if flags & IS_FOLDER:
            for child in range(offset, offset + size):
                self.read_folder(child, path)
        else:
            self.files[path] = (part, offset, size)

    def name_of(self, name_hash, place):
        if not self.names:
            return f'{name_hash:08x}'
        start = self.names + place
        return self.list[start:self.list.index(0, start)].decode('latin1')

    def get(self, path):
        part, offset, size = self.files[path]
        with self.open(f'.M{part:02}') as file:
            file.seek(offset)
            return file.read(size)


def main():
    command, version, name, *rest = sys.argv[1:] if len(sys.argv) > 3 else sys.exit(__doc__)
    pack = Pack(version, name)
    if command == 'get':
        pathlib.Path(rest[1]).write_bytes(pack.get(rest[0]))
        return
    wanted = rest[0].lower() if rest else ''
    found = [path for path in pack.files if wanted in path.lower()]
    print(f'{name}: {len(pack.files)} files in {pack.parts} parts, {len(found)} of them asked for')
    for path in found[:MOST_SHOWN]:
        print(pack.files[path], path)


if __name__ == '__main__':
    main()
