"""Makes build/gen/art_names.h for host/art, the names of the race screen's parts out of Re-Transformed's source, and with it
program_keys.h (program_keys.py).

usage: python scripts/art_names.py
"""
import re

import program_keys
from common import BUILD, RE_TRANSFORMED, write_if_changed

HUD_NAMES = RE_TRANSFORMED / 'recon/Libraries/Race/Source/HUDHashMap.cpp'
OUT = BUILD / 'gen/art_names.h'


def hud_names():
    source = HUD_NAMES.read_text(encoding='latin1')
    names = sorted(set(re.findall(r'm_name = "([A-Z0-9_]+)"', source)))
    assert len(names) > 100
    return names


def main():
    program_keys.main()
    names = ', '.join(f'"{name}"' for name in hud_names())
    write_if_changed(OUT, f'// made by art_names.py\nconst char* const kHudNames[] = {{ {names} }};\n')


if __name__ == '__main__':
    main()
