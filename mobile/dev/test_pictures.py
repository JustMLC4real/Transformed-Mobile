"""Makes host/app/test_pictures.inl: how the places of the device test look, roughly, on a device that draws them well.

usage: python dev/test_pictures.py <run.log of a device test>     (its first run: with SASRT_TESTSPOTS=60,180)
"""
import pathlib
import re
import sys

PLACES = (60, 180)  # updates since the race began: until about 200 it is the same each time
LEVEL = 'verylow'  # the first of the test
TARGET = pathlib.Path(__file__).parent.parent / 'host/app/test_pictures.inl'


def main():
    log = pathlib.Path(sys.argv[1]).read_text(encoding='utf-8', errors='replace')
    found = re.findall(rf'the picture of {LEVEL} at update (\d+):.*\n.*roughly ([0-9a-f]+)', log)
    pictures = sorted((int(update), colours) for update, colours in found if int(update) in PLACES)
    if not pictures:
        sys.exit('no pictures in that log')
    TARGET.write_text('// Made by dev/test_pictures.py from a log: the update, and 12 by 9 squares with red, green and blue.\n'
                      + ''.join(f'{{{update}, "{colours}"}},\n' for update, colours in pictures), encoding='utf-8', newline='\n')
    print(f'{len(pictures)} pictures -> {TARGET.name}')


if __name__ == '__main__':
    main()
