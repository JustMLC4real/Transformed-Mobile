"""Makes build/gen/art_names.h for host/art, out of Re-Transformed's source: the key of the game's packs, and the names
of the race screen's parts. The iOS app takes the key out of the player's own program (host/ios/player_program.mm), so there
it is only told where that is.

usage: python scripts/art_names.py
"""
import re

import paths
from common import BUILD, IS_IOS, RE_TRANSFORMED, write_if_changed

PACK_READER = RE_TRANSFORMED / 'recon/ATG/SumoLibraries/Sdk/SlFile/Common/SlFileSystemPackFile.cpp'
HUD_NAMES = RE_TRANSFORMED / 'recon/Libraries/Race/Source/HUDHashMap.cpp'
OUT = BUILD / 'gen/art_names.h'


def pack_key():
    """The 1024 bytes the lists of the game's packs are scrambled with."""
    source = PACK_READER.read_text(encoding='latin1')
    table = source[source.index('g_random[1024] ='):].split('{', 1)[1].split('}', 1)[0]
    key = re.findall(r'\d+', table)
    assert len(key) == 1024
    return key


def hud_names():
    source = HUD_NAMES.read_text(encoding='latin1')
    names = sorted(set(re.findall(r'm_name = "([A-Z0-9_]+)"', source)))
    assert len(names) > 100
    return names


def key_lines():
    if IS_IOS:
        place = paths.pc_program().read_bytes().index(bytes(map(int, pack_key())))
        return f'extern unsigned char kPackKey[1024];\nconst unsigned kPackKeyInProgram = {place};\n'
    return f'const unsigned char kPackKey[1024] = {{ {", ".join(pack_key())} }};\n'


def main():
    names = ', '.join(f'"{name}"' for name in hud_names())
    write_if_changed(OUT, '// made by art_names.py\n' + key_lines() +
                          f'const char* const kHudNames[] = {{ {names} }};\n')


if __name__ == '__main__':
    main()
