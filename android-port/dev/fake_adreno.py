"""Starts the game on a driver for Adreno chips, such as Turnip, on a device without one: the kernel's side of the chip is
imitated (dev/fake_adreno.cpp). Nothing is drawn, so the picture tells nothing. It shows that the driver starts on such a
chip, has what the game needs, and takes its programs.

usage: python dev/fake_adreno.py <driver.so> [--race <seconds>] [--game <folder>] [chips, such as 740 830]
  --race   drives a race for so long, with everything of the High level; without it only the chip test's pictures
  --game   the folder on the device with the game (that of the app)
ANDROID_SERIAL names the device; one with a 64-bit ARM processor that runs programs of 32 bits.
"""
import argparse
import pathlib
import re
import shlex
import sys

from device import APP, BUILD, adb, run, shell

sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / 'scripts'))
from common import ANDROID_TARGET, CLANGXX, PORT  # noqa: E402

FOLDER = '/data/local/tmp/adreno'
LIBRARY = BUILD / 'libfake_adreno.so'
# KGSL's chip id and the size of the chip's own memory, as in Mesa's freedreno_devices.py
CHIPS = {'610': (0x06010000, 0x80000), '619': (0x06010900, 0x80000), '642L': (0x06030500, 0x80000),
         '650': (0x06050000, 0x120000), '660': (0x06060000, 0x180000), '690': (0x06090000, 0x400000),
         '710': (0x07010000, 0x80000), '720': (0x43020000, 0x100000), '725': (0x07030002, 0x200000),
         '730': (0x07030001, 0x200000), '740': (0x43050a01, 0x300000), '750': (0x43051401, 0x300000),
         '829': (0x44030a20, 0x200000), '830': (0x44050001, 0xc00000)}
RACE = ('SART_AUTORACE=4,1 SART_AUTOHUD=1 SART_SEED=5 SART_SKIPINTRO=1 SART_TOUCHMODE=mobile SASRT_SCENE=100 SART_FRAMECAP=30 '
        'SART_SHADOWLEVEL=2 SART_SHADOWQUALITY=1 SART_AMBIENTOCCLUSION=1 SART_ANTIALIAS=1 SART_WATERLEVEL=2')
WRONG = re.compile(r"err:|CRASH|FAKE CHIP|NOT AVAILABLE|not compiled|Missing:|Skipping:|can't be opened")


def prepare(driver, game):
    built = run(CLANGXX, ANDROID_TARGET, '-std=c++20', '-O2', '-shared', '-fPIC', '-static-libstdc++',
                PORT / 'dev/fake_adreno.cpp', '-o', LIBRARY)
    if built.returncode:
        sys.exit(built.stderr)
    shell(f'mkdir -p {FOLDER}/save {FOLDER}/game; cd {FOLDER}/game; ln -sfn {game}/Data Data; '
          f'ln -sfn {game}/ASN_App_PcDx9_Final.exe ASN_App_PcDx9_Final.exe')
    adb('push', '--sync', BUILD / 'host/sasrt', BUILD / 'dxvk/libdxvk_d3d9.so', BUILD / 'game.macho', BUILD / 'game.macho.map',
        LIBRARY, f'{FOLDER}/')
    adb('push', '--sync', BUILD / 'shaders', f'{FOLDER}/game/')
    adb('push', driver, f'{FOLDER}/driver.so')
    shell(f'chmod 755 {FOLDER}/sasrt')


def start(chip, seconds):
    """The log of one run."""
    number, memory = CHIPS[chip]
    what = f'./sasrt {FOLDER}/game {FOLDER}/game.macho -noaudio -touch' if seconds else f'./sasrt chip {FOLDER}'
    return shell(f'cd {FOLDER} && rm -rf cache save/* result.txt && env LD_PRELOAD={FOLDER}/libfake_adreno.so FAKE_CHIP={number:#x} '
                 f'TU_DEBUG=noconform '  # (as host/app/player_driver.cpp)
                 f'FAKE_GMEM={memory} SASRT_VULKAN={FOLDER}/driver.so SASRT_OWNWINDOW=1 SASRT_DXVK={FOLDER}/libdxvk_d3d9.so '
                 f'SASRT_SAVE={FOLDER}/save SASRT_SIZE=1280x590 {RACE if seconds else ""} '
                 f'timeout -s KILL {seconds or 40} {what} 2>&1; echo; echo "result: $(tail -1 result.txt)"')


def judge(log, seconds):
    device = re.search(r'Found device: (.*)', log)
    frames = [int(count) for count in re.findall(r'frames: (\d+)', log)]
    is_right = frames and frames[-1] > 100 if seconds else 'result: done' in log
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
    parser.add_argument('--game', default=f'/sdcard/Android/data/{APP}/files')
    parser.add_argument('chips', nargs='*')
    arguments = parser.parse_intermixed_args()
    prepare(arguments.driver, shlex.quote(arguments.game))
    (BUILD / 'adreno').mkdir(exist_ok=True)
    for chip in arguments.chips or CHIPS:
        print(f'Adreno {chip}', flush=True)
        log = start(chip, arguments.race)
        (BUILD / f'adreno/{chip}.log').write_text(log, encoding='utf-8')
        judge(log, arguments.race)
    shell(f'rm -r {FOLDER}')


if __name__ == '__main__':
    main()
