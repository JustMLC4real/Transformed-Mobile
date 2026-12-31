"""Compares the pictures of two separate runs of the picture test (parity.py): what a setting of the whole run changes,
such as a texture format or the precision of the shaders, which no switch inside one run can show.

Two runs draw the same frame only at the start line of a race, before anything has gone its own way, so make both with
--moments 2. What moves by itself there (flags, snow, the HUD sliding in) is found with a third run that has the settings
of the first: where those two differ, the pixels are left out.

usage: python dev/android/parity_runs.py <first run> <second run> [--noise <run like the first>] [--way 0]
Prints for each picture how much of it differs, as parity.py does.
"""
import argparse

import numpy

from parity import BUILD, LIMITS, read_picture

SPREAD = 3  # pixels around one that moves by itself that are left out with it


def spread(mask, pixels):
    """The mask with every marked pixel spread over its neighbours."""
    grown = mask.copy()
    for down in range(-pixels, pixels + 1):
        for across in range(-pixels, pixels + 1):
            grown |= numpy.roll(numpy.roll(mask, down, axis=0), across, axis=1)
    return grown


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('first')
    parser.add_argument('second')
    parser.add_argument('--noise')
    parser.add_argument('--way', default='0')
    arguments = parser.parse_args()
    runs = BUILD / 'parity'
    shares = []
    for folder in sorted(path for path in (runs / arguments.first).iterdir() if path.is_dir()):
        for picture in sorted(folder.glob(f'*_{arguments.way}.bmp')):
            others = [runs / name / folder.name / picture.name for name in (arguments.second, arguments.noise) if name]
            missing = [str(other.relative_to(runs)) for other in others if not other.exists()]
            if missing:
                print(f'{folder.name} {picture.stem}: no picture {", ".join(missing)}')
                continue
            first = read_picture(picture)
            difference = numpy.abs(first - read_picture(others[0])).max(axis=2)
            compared = numpy.ones(difference.shape, bool)
            if arguments.noise:
                compared = ~spread(numpy.abs(first - read_picture(others[1])).max(axis=2) > LIMITS[0], SPREAD)
            values = difference[compared]
            shares.append([(values > limit).mean() for limit in LIMITS])
            told = ' '.join(f'>{limit}: {100.0 * share:6.3f}%' for limit, share in zip(LIMITS, shares[-1]))
            print(f'{folder.name} {picture.stem}: {told}  mean {values.mean():5.2f}  most {int(values.max()):3d}'
                  f'   ({100.0 * compared.mean():5.1f}% of the picture compared)')
    if shares:
        means = numpy.array(shares).mean(axis=0)
        print('all: ' + ' '.join(f'>{limit}: {100.0 * mean:6.3f}%' for limit, mean in zip(LIMITS, means)))


if __name__ == '__main__':
    main()
