"""Makes build/gen/art_names.h for host/art: where the key of the game's packs is in the player's own PC program (the app
comes without the key itself), and out of Re-Transformed's source the names of the race screen's parts.

usage: python scripts/art_names.py
"""
import re
import zlib

import paths
from common import BUILD, RE_TRANSFORMED, write_if_changed

PACK_READER = RE_TRANSFORMED / 'recon/ATG/SumoLibraries/Sdk/SlFile/Common/SlFileSystemPackFile.cpp'
HUD_NAMES = RE_TRANSFORMED / 'recon/Libraries/Race/Source/HUDHashMap.cpp'
OUT = BUILD / 'gen/art_names.h'


def pack_key():
    """The 1024 bytes the lists of the game's packs are scrambled with."""
    source = PACK_READER.read_text(encoding='latin1')
    table = source[source.index('g_random[1024] ='):].split('{', 1)[1].split('}', 1)[0]
    key = bytes(int(value) for value in re.findall(r'\d+', table))
    assert len(key) == 1024
    return key


def hud_names():
    source = HUD_NAMES.read_text(encoding='latin1')
    names = sorted(set(re.findall(r'm_name = "([A-Z0-9_]+)"', source)))
    assert len(names) > 100
    return names


def main():
    key = pack_key()
    program = paths.pc_program().read_bytes()
    assert program.count(key) == 1
    names = ', '.join(f'"{name}"' for name in hud_names())
    write_if_changed(OUT, '// made by art_names.py\n'
                          f'const int64_t kKeyPlace = {program.index(key)};\n'
                          f'const uint32_t kKeySize = {len(key)}, kKeySum = {zlib.crc32(key)}u; // (CRC-32)\n'
                          f'const char* const kHudNames[] = {{ {names} }};\n')


if __name__ == '__main__':
    main()
