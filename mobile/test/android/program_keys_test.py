"""The keys of the game's files come out of the player's PC program (host/image/program_keys.cpp). With the right program the
game starts; with one that has another byte in a key, or without one, it stops at once and the log says why.

usage: python test/android/program_keys_test.py
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
import common  # noqa: E402,F401  (it tells where the rest is)
import bare_game  # noqa: E402
import program_keys  # noqa: E402
from device import shell  # noqa: E402

PROGRAM = f'{bare_game.FOLDER}/game/ASN_App_PcDx9_Final.exe'
DAMAGED = "is not the PC version's program that the port knows"
MISSING = "the PC version's program is not there"


def damage(place):
    """The program with one byte changed, in the place of the link to the real one."""
    shell(f'real=$(readlink {PROGRAM}); rm {PROGRAM}; cp "$real" {PROGRAM}; '
          f"printf '\\125\\252' | dd of={PROGRAM} bs=1 seek={place.start + 5} conv=notrunc 2>/dev/null")


def main():
    wrong = []

    def expect(what, said, seconds=25):
        log = bare_game.start('SART_SKIPINTRO=1', seconds)
        stopped = ''.join(re.findall(r'STOPPED: (.*)', log)[:1])
        has_started = 'constructors done' in log
        is_right = said in stopped and not has_started if said else has_started and not stopped and 'frames: ' in log
        print(f'{what}: {"right" if is_right else "WRONG"} ({stopped or "started"})')
        if not is_right:
            wrong.append(what)

    try:
        bare_game.prepare()
        expect('the right program', '')
        for name, place in program_keys.PLACES.items():
            bare_game.prepare()
            damage(place)
            expect(f'another key {name}', DAMAGED)
            shell(f'rm {PROGRAM}')
        expect('no program', MISSING)
    finally:
        bare_game.tidy()
    sys.exit('WRONG: ' + ', '.join(wrong) if wrong else 0)


if __name__ == '__main__':
    main()
