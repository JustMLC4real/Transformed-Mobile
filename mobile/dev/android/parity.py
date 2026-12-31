"""Shows that the port draws the same picture as the original: the same frames of a race, held still, drawn the port's way
and the original's, and how much the two differ.

The game does the drawing (guest/src/test/ParityTest.cpp, SlSceneShortcuts.h); this starts it for each track, fetches the
pictures and compares them.

usage: python dev/android/parity.py <name> [--phone] [--tracks 0,0 0,1 ...] [--menu "A W A"] [--moments 300,900,1500]
                            [--ways 0,all] [--level high] [VAR=value ...]
  --phone     in the app on the phone (ANDROID_SERIAL names it); without it the emulator, without the app
  --tracks    cup,track of each race (all twenty; 10,0 is Outrun Bay)
  --menu      instead of races: these presses in the menus (SART_MENUKEYS in SartTestHooks.h), on the emulator only
  --moments   60 Hz updates after the start of the race at which the frame is held; in the menus, after the game's start
  --ways      what is left out of the port's shortcuts in each picture: sums of SlSceneShortcut values, or "all". The
              first is compared with each of the others
  --level     the launcher's level the race is driven at: low, medium, high or ultra
Made: build/parity/<name>/<cup>_<track>/<moment>_<way>.bmp, report.txt, and worst.png: the moments that differ most,
with the first way, the other and the difference four times as strong.
"""
import argparse
import pathlib
import shlex
import shutil
import subprocess
import sys
import time

import numpy

from device import ADB, APP, BUILD, GAME_FOLDER, SERIAL, adb, run, shell
from run_game import FROM_IOS, PROGRAM

# The levels as the launcher hands them to the game (SettingList.java), without the resolution.
LEVELS = {
    'low': 'SASRT_SCENE=60 SART_SHADOWLEVEL=2 SART_SHADOWQUALITY=1 SART_AMBIENTOCCLUSION=0 SART_ANTIALIAS=1 '
           'SART_TEXTUREFILTER=2 SART_TEXTURELEVEL=2 SART_MODELLEVEL=0 SART_WATERLEVEL=2 SART_REFLECTIONS=0 SART_MOTIONBLUR=0',
    'medium': 'SASRT_SCENE=75 SART_SHADOWLEVEL=2 SART_SHADOWQUALITY=1 SART_AMBIENTOCCLUSION=1 SART_ANTIALIAS=1 '
              'SART_TEXTUREFILTER=2 SART_TEXTURELEVEL=2 SART_MODELLEVEL=1 SART_WATERLEVEL=2 SART_REFLECTIONS=0 SART_MOTIONBLUR=0',
    'high': 'SASRT_SCENE=100 SART_SHADOWLEVEL=2 SART_SHADOWQUALITY=1 SART_AMBIENTOCCLUSION=1 SART_ANTIALIAS=1 '
            'SART_TEXTUREFILTER=2 SART_TEXTURELEVEL=2 SART_MODELLEVEL=1 SART_WATERLEVEL=2 SART_REFLECTIONS=0 SART_MOTIONBLUR=0',
    'ultra': 'SASRT_SCENE=100 SART_SHADOWLEVEL=3 SART_SHADOWQUALITY=2 SART_AMBIENTOCCLUSION=2 SART_ANTIALIAS=1 '
             'SART_TEXTUREFILTER=4 SART_TEXTURELEVEL=2 SART_MODELLEVEL=2 SART_WATERLEVEL=3 SART_REFLECTIONS=1 SART_MOTIONBLUR=0',
}
ALL_TRACKS = [f'{cup},{track}' for cup in range(5) for track in range(4)]
# (SASRT_DIRECT=0: a frame that is drawn straight into the window can't be read)
RACE = 'SASRT_DIRECT=0 SART_AUTOHUD=1 SART_SEED=5 SART_SKIPINTRO=1 SART_TOUCHMODE=mobile SART_FRAMECAP=60 SASRT_SOUND=mute'
PHONE_FOLDER = f'/sdcard/Android/data/{APP}/files'
SECONDS_TO_LOAD = 45  # at most, before the race starts
LIMITS = (2, 8, 32)   # differences of a colour, of 255, that are counted
ALL_SHORTCUTS = '63'  # SlSceneShortcut::kAll (guest/include/SlSceneShortcuts.h)


def read_arguments():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('name')
    parser.add_argument('variables', nargs='*')
    parser.add_argument('--phone', action='store_true')
    parser.add_argument('--tracks', nargs='+', default=ALL_TRACKS)
    parser.add_argument('--menu')
    parser.add_argument('--moments', default='300,900,1500,2100')
    parser.add_argument('--ways', default='0,all')
    parser.add_argument('--level', default='high', choices=list(LEVELS))
    return parser.parse_intermixed_args()


def environment(arguments, track):
    """The game's settings for one race, or for the menus (track 'menu')."""
    if track == 'menu':
        what = f'SART_AUTOMENU=1 SART_SKIPINTRO=1 SART_TOUCHMODE=mobile SART_PARITY_FROM=start {shlex.quote("SART_MENUKEYS=" + arguments.menu)}'
    else:
        what = f'SART_AUTORACE={track} {RACE}'
    return (f'{what} {LEVELS[arguments.level]} SART_PARITY={arguments.moments} SART_PARITY_WAYS={arguments.ways} '
            f'{" ".join(arguments.variables)}')


def seconds_allowed(arguments):
    moments = [int(moment) for moment in arguments.moments.split(',')]
    pictures = len(moments) * len(arguments.ways.split(','))
    return SECONDS_TO_LOAD + max(moments) // 60 + pictures * 6 + 20


# ---- on the emulator: the game by itself

def prepare_emulator():
    shell(f'mkdir -p {GAME_FOLDER}/bin')
    adb('push', '--sync', *PROGRAM, f'{GAME_FOLDER}/bin/')
    adb('push', '--sync', *(path for path in FROM_IOS if path.exists()), f'{GAME_FOLDER}/')
    adb('push', '--sync', BUILD / 'shaders', f'{GAME_FOLDER}/')


def race_on_emulator(arguments, track):
    """Returns the game's log and where its pictures are."""
    variables = f'SASRT_LIBRARIES={GAME_FOLDER}/bin SASRT_SIZE=1386x636 {environment(arguments, track)}'
    command = (f'cd {GAME_FOLDER} && rm -rf parity && chmod 755 bin/sasrt && env {variables} '
               f'timeout -s KILL {seconds_allowed(arguments)} bin/sasrt {GAME_FOLDER} {GAME_FOLDER}/bin/game.so '
               f'-noaudio{"" if track == "menu" else " -touch"} 2>&1')
    return run(ADB, '-s', SERIAL, 'shell', command, encoding='utf-8').stdout, f'{GAME_FOLDER}/parity'


# ---- on the phone: the game in the app

def prepare_phone():
    state = shell(f'dumpsys window | grep mDreamingLockscreen; pidof {APP}:game; true')
    if 'mDreamingLockscreen=false' not in state or state.strip().splitlines()[-1].isdigit():
        sys.exit('the phone is locked, or the game runs on it')
    shell('settings put global stay_on_while_plugged_in 2; cmd display power-reset 0')  # awake, and the panel on


def race_on_phone(arguments, track):
    shell(f'rm -rf {PHONE_FOLDER}/parity')
    shell(f'am start -n {APP}/nl.sasrt.game.GameActivity --es options {shlex.quote(environment(arguments, track))}')
    deadline = time.time() + seconds_allowed(arguments)
    time.sleep(8)
    while time.time() < deadline and shell(f'pidof {APP}:game || true'):
        time.sleep(2)
    shell(f"su -c 'kill $(pidof {APP}:game)' 2>/dev/null || true")
    return shell(f'cat {PHONE_FOLDER}/run.log'), f'{PHONE_FOLDER}/parity'


# ---- the pictures

def fetch(device_folder, folder):
    """The pictures of one race, as <moment>_<way>.bmp."""
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    scratch = folder / 'fetched'
    run(ADB, '-s', SERIAL, 'pull', device_folder, scratch)
    for picture in sorted(scratch.glob('*/frame_000.bmp')):
        if picture.parent.name != 'first':
            picture.replace(folder / (picture.parent.name + '.bmp'))
    shutil.rmtree(scratch, ignore_errors=True)


def read_picture(path):
    """A 24-bit .bmp as rows of red, green and blue, top row first."""
    data = path.read_bytes()
    start = int.from_bytes(data[10:14], 'little')
    width = int.from_bytes(data[18:22], 'little')
    height = int.from_bytes(data[22:26], 'little')
    line = (width * 3 + 3) & ~3
    rows = numpy.frombuffer(data, numpy.uint8, line * height, start).reshape(height, line)[::-1, :width * 3]
    return rows.reshape(height, width, 3)[:, :, ::-1].astype(numpy.int16)


def compare(first, second):
    """The largest difference of the three colours at each pixel."""
    return numpy.abs(read_picture(first) - read_picture(second)).max(axis=2)


def tell(difference):
    shares = ' '.join(f'>{limit}: {100.0 * (difference > limit).mean():6.3f}%' for limit in LIMITS)
    return f'{shares}  mean {difference.mean():5.2f}  most {int(difference.max()):3d}'


def write_sheet(rows, target):
    """rows: (first picture, second picture) of the moments that differ most."""
    if not rows:
        return
    inputs, parts = [], []
    for number, (first, second) in enumerate(rows):
        inputs += ['-i', str(first), '-i', str(second)]
        a, b = 2 * number, 2 * number + 1
        parts.append(f'[{a}]split[a{number}][c{number}];[{b}]split[b{number}][d{number}];'
                     f'[c{number}][d{number}]blend=all_mode=difference,lutrgb=r=val*4:g=val*4:b=val*4[e{number}];'
                     f'[a{number}][b{number}][e{number}]hstack=3,scale=2400:-2[r{number}]')
    stack = ''.join(f'[r{number}]' for number in range(len(rows))) + f'vstack={len(rows)}' if len(rows) > 1 else '[r0]null'
    result = run('ffmpeg', '-v', 'error', '-y', *inputs, '-filter_complex', ';'.join(parts) + ';' + stack, target)
    print(result.stderr.strip() or f'the worst moments -> {target.relative_to(BUILD.parent)}')


def main():
    arguments = read_arguments()
    out = BUILD / 'parity' / arguments.name
    out.mkdir(parents=True, exist_ok=True)
    prepare_phone() if arguments.phone else prepare_emulator()
    ways = arguments.ways.replace('all', ALL_SHORTCUTS).split(',')
    lines, found = [], []
    for track in ['menu'] if arguments.menu else arguments.tracks:
        log, device_folder = (race_on_phone if arguments.phone else race_on_emulator)(arguments, track)
        folder = out / track.replace(',', '_')
        fetch(device_folder, folder)
        (folder / 'run.log').write_text(log, encoding='utf-8', errors='replace')
        note = '' if 'parity: done' in log else '   (the test did not finish)'
        note += '   CRASH' if 'CRASH' in log else ''
        for moment in arguments.moments.split(','):
            for way in ways[1:]:
                first, second = folder / f'{moment}_{ways[0]}.bmp', folder / f'{moment}_{way}.bmp'
                if not first.exists() or not second.exists():
                    lines.append(f'{track} update {moment:>5} way {ways[0]} against {way}: no picture{note}')
                    continue
                difference = compare(first, second)
                lines.append(f'{track} update {moment:>5} way {ways[0]} against {way}: {tell(difference)}{note}')
                found.append(((difference > LIMITS[1]).mean(), first, second))
            print(lines[-1], flush=True)
    if arguments.phone:
        shell('cmd display power-off 0')  # the panel off again: no burn-in
    (out / 'report.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    found.sort(key=lambda entry: -entry[0])
    write_sheet([(first, second) for _, first, second in found[:4]], out / 'worst.png')


if __name__ == '__main__':
    main()
