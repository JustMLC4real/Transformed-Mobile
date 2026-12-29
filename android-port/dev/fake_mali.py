"""Starts the game on Arm's own driver for Mali chips, on a device without one: the kernel's side of the chip is imitated
(dev/fake_mali.cpp). Nothing is drawn, so the picture tells nothing. It shows that the driver starts, has what the game
needs, and takes its programs.

usage: python dev/fake_mali.py <folder> [--race <seconds>] [--with NAME=value ...] [chips, such as G78]
  <folder>  libGLES_mali.so and vulkan.mali.so out of a phone's firmware (dev/makers_driver.py)
ANDROID_SERIAL names the device; the emulator will do.
"""
import argparse
import sys

import bare_game
import makers_driver
from device import BUILD, adb
from fake_adreno import RACE, judge
from common import ANDROID_TARGET, CLANGXX, PORT, run  # (fake_adreno made its folder known)

FOLDER = bare_game.FOLDER
LIBRARY = BUILD / 'libfake_mali.so'
# GPU_ID, and which cores there are. A driver takes only those that it was made for: that of the Pixel 6 the G68 and G78.
CHIPS = {'G52': (0x70021000, 0x3), 'G72': (0x62210010, 0x7), 'G76': (0x70010000, 0xfff), 'G57': (0x90030010, 0x3),
         'G77': (0x90000010, 0x1ff), 'G68': (0x90040010, 0xf), 'G68-Exynos': (0x90021010, 0xf), 'G78': (0x92020010, 0xfffff),
         'G610': (0xa8670010, 0xf), 'G710': (0xa8620010, 0x7f), 'G710-Dimensity': (0xa0020000, 0x3f)}


def prepare(package):
    """Puts all in its place; the libraries to open before the driver."""
    built = run(CLANGXX, ANDROID_TARGET, '-std=c++20', '-O2', '-shared', '-fPIC', '-Wl,-z,global', '-static-libstdc++',
                PORT / 'dev/fake_mali.cpp', '-o', LIBRARY)
    if built.returncode:
        sys.exit(built.stderr)
    driver, others = makers_driver.make_ready(package)
    bare_game.prepare(LIBRARY, *others)
    adb('push', driver, f'{FOLDER}/driver.so')
    return ':'.join(f'{FOLDER}/{path.name}' for path in [LIBRARY, *others])


def environment(chip, before):
    number, cores = CHIPS[chip]
    return f'{makers_driver.SIMPLER} SASRT_CHIP={before} FAKE_CHIP={number:#x} FAKE_CORES={cores:#x}'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('driver')
    parser.add_argument('--race', type=int, default=0)
    parser.add_argument('--with', dest='more', action='append', default=[])
    parser.add_argument('chips', nargs='*')
    arguments = parser.parse_intermixed_args()
    before = prepare(arguments.driver)
    (BUILD / 'mali').mkdir(exist_ok=True)
    for chip in arguments.chips or CHIPS:
        print(f'Mali {chip}', flush=True)
        log = bare_game.start(
            f'{environment(chip, before)} {" ".join(arguments.more)} '
            f'SASRT_VULKAN={FOLDER}/driver.so SASRT_OWNWINDOW=1 {RACE if arguments.race else ""}', arguments.race)
        (BUILD / f'mali/{chip}.log').write_text(log, encoding='utf-8')
        judge(log, arguments.race)
    bare_game.tidy()


if __name__ == '__main__':
    main()
