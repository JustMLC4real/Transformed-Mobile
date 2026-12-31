"""Starts the game on a driver for Adreno chips, Turnip or Qualcomm's own, on a device without one: the kernel's side of the chip is
imitated (fake_adreno.cpp). Nothing is drawn, so the picture tells nothing. It shows that the driver starts on such a
chip, has what the game needs, and takes its programs.

usage: python dev/android/fake_adreno.py <driver> [--race <seconds>] [--with NAME=value ...] [chips, such as 740 830]
  <driver> Turnip's .so, or the unpacked folder of a driver of Qualcomm's (makers_driver.py)
  --race   drives a race for so long, with everything of the High level; without it only the chip test's pictures
ANDROID_SERIAL names the device; the emulator will do.
"""
import argparse
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import CLANGXX, PORT  # noqa: E402  (it tells where the rest is)
import bare_game  # noqa: E402
import makers_driver  # noqa: E402
from device import BUILD, TARGET, adb, run  # noqa: E402


FOLDER = bare_game.FOLDER
LIBRARY = BUILD / 'libfake_adreno.so'
# KGSL's chip id and the size of the chip's own memory, as in Mesa's freedreno_devices.py
CHIPS = {'505': (0x05000500, 0x22000), '506': (0x05000600, 0x22000), '512': (0x05010200, 0x44000),
         '530': (0x05030002, 0x100000), '540': (0x05040001, 0x100000),
         '610': (0x06010000, 0x80000), '619': (0x06010900, 0x80000), '620': (0x06020000, 0x80000),
         '640': (0x06040001, 0x100000), '642L': (0x06030500, 0x80000),
         '650': (0x06050000, 0x120000), '660': (0x06060000, 0x180000), '690': (0x06090000, 0x400000),
         '710': (0x07010000, 0x80000), '720': (0x43020000, 0x100000), '725': (0x07030002, 0x200000),
         '730': (0x07030001, 0x200000), '740': (0x43050a01, 0x300000), '750': (0x43051401, 0x300000),
         '829': (0x44030a20, 0x200000), '830': (0x44050001, 0xc00000),
         '840': (0x44050a31, 0x1200000)}
RACE = f'SART_AUTORACE=4,1 SART_AUTOHUD=1 SART_SEED=5 SART_SKIPINTRO=1 SART_TOUCHMODE=mobile SART_FRAMECAP=30 {bare_game.HIGH}'
WRONG = re.compile(r"err:|CRASH|FAKE CHIP|NOT AVAILABLE|not compiled|Failed to compile|Missing:|Skipping:|JustVK: vk|the driver is stuck|can't be opened")


def prepare(driver):
    """Puts all in its place; the libraries to open before the driver."""
    built = run(CLANGXX, TARGET, '-std=c++20', '-O2', '-shared', '-fPIC', '-Wl,-z,global', '-static-libstdc++',
                PORT / 'dev/android/fake_adreno.cpp', '-o', LIBRARY)
    if built.returncode:
        sys.exit(built.stderr)
    driver, others = makers_driver.make_ready(driver) if pathlib.Path(driver).is_dir() else (driver, [])
    bare_game.prepare(LIBRARY, *others)
    adb('push', driver, f'{FOLDER}/driver.so')
    return ':'.join(f'{FOLDER}/{path.name}' for path in [LIBRARY, *others])


def environment(chip, before):
    number, memory = CHIPS[chip]
    translator = makers_driver.SIMPLER if chip == '840' else ''
    return (f'{translator} SASRT_CHIP={before} FAKE_CHIP={number:#x} FAKE_GMEM={memory} '
            f'FAKE_MICROCODE={f"0x01{chip}fff" if chip >= "7" else "0x016ee1ff"}')


def start(chip, seconds, before, more=()):
    return bare_game.start(f'{environment(chip, before)} SASRT_VULKAN={FOLDER}/driver.so SASRT_OWNWINDOW=1 '
                           f'TU_DEBUG=noconform {" ".join(more)} {RACE if seconds else ""}',  # (the word: as android/native/player_driver.cpp)
                           seconds)


def judge(log, seconds):
    device = re.search(r'Found device: (.*)', log)
    frames = [int(count) for count in re.findall(r'frames: (\d+)', log)]
    is_right = frames and frames[-1] > 100 if seconds else log.rstrip().endswith('done')
    lines = [line for line in log.splitlines() if WRONG.search(line)]
    outcome = f'{frames[-1] if frames else 0} frames' if seconds else 'all pictures made'
    print(f'  {"right" if is_right and not lines else "WRONG"}: {device[1] if device else "no device"}, '
          f'{outcome if is_right else "did not get there"}')
    for line in sorted(set(lines), key=lines.index)[:6]:
        print('      ' + line[:200])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('driver')
    parser.add_argument('--race', type=int, default=0)
    parser.add_argument('--with', dest='more', action='append', default=[])
    parser.add_argument('chips', nargs='*')
    arguments = parser.parse_intermixed_args()
    before = prepare(arguments.driver)
    (BUILD / 'adreno').mkdir(exist_ok=True)
    for chip in arguments.chips or CHIPS:
        print(f'Adreno {chip}', flush=True)
        log = start(chip, arguments.race, before, arguments.more)
        (BUILD / f'adreno/{chip}.log').write_text(log, encoding='utf-8')
        judge(log, arguments.race)
    bare_game.tidy()


if __name__ == '__main__':
    main()
