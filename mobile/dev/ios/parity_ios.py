"""Shows whether JustMTL draws the same picture as JustVK, on the iPhone or iPad on the cable: the same moments of a race, held
still by the game (guest/src/test/ParityTest.cpp), drawn with each.

usage: python3 dev/ios/parity_ios.py [--tracks 0,0 2,1 ...] [--moments 2] [words for options.txt ...]
Each race is driven three times: with JustVK, with JustMTL, and with JustVK again, which shows what moves by itself (flags, snow):
that is left out. At the start line (moment 2) the camera is at the same place every time; later on it may not be.
Made: build_ios/parity/<cup>_<track>/<moment>_<run>.bmp, and <moment>.png with the first two and their difference.
Needs ios_device.c built, and Apple's image for developers mounted with it.
"""
import argparse
import pathlib
import subprocess
import sys
import time

from race_ios import APP, BUILD, device, set_options

SOURCE = pathlib.Path(__file__).resolve().parent / 'picture_difference.c'
PROGRAM = BUILD / 'picture_difference'
OUT = BUILD / 'parity'
GAME = 'SASRT-PC'  # the PC version's folder in the app's documents
RUNS = {'justvk': 'justvk', 'justmtl': 'justmtl', 'again': 'justvk'}  # name: renderer
SECONDS_TO_LOAD = 75  # at most
SECONDS_FOR_A_PICTURE = 6
SMALLEST = 100000  # bytes of a picture


def pull(there, here):
    here.unlink(missing_ok=True)
    try:
        device('pull', APP, there, here)
    except SystemExit:
        return False
    return here.exists()


def drive(track, moments, renderer, words, log):
    """Whether the game made all of its pictures."""
    # (a frame that is drawn straight into the window can't be read)
    set_options([f'SASRT_RENDERER={renderer}', 'SASRT_DIRECT=0', f'SART_PARITY={moments}', 'SART_PARITY_WAYS=0', *words])
    device('start', APP, f'SART_AUTORACE={track}', 'SART_SEED=5', 'SART_SKIPINTRO=1')
    times = [int(moment) for moment in moments.split(',')]
    deadline = time.time() + SECONDS_TO_LOAD + max(times) / 60 + len(times) * SECONDS_FOR_A_PICTURE
    while time.time() < deadline:
        time.sleep(4)
        if pull('run.log', log) and 'parity: done' in log.read_text(errors='replace'):
            return True
    return False


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--tracks', nargs='+', default=['0,0'])
    parser.add_argument('--moments', default='2')
    parser.add_argument('words', nargs='*')
    arguments = parser.parse_intermixed_args()
    if subprocess.run(['clang', '-O2', '-Wall', '-o', PROGRAM, SOURCE]).returncode:
        sys.exit('the comparison was not built')
    try:
        for track in arguments.tracks:
            folder = OUT / track.replace(',', '_')
            folder.mkdir(parents=True, exist_ok=True)
            for name, renderer in RUNS.items():
                log = folder / f'{name}.log'
                if not drive(track, arguments.moments, renderer, arguments.words, log):
                    print(f'{track} {name}: the test did not finish', flush=True)
                for moment in arguments.moments.split(','):
                    pull(f'{GAME}/parity/{moment}_0/frame_000.bmp', folder / f'{moment}_{name}.bmp')
            for moment in arguments.moments.split(','):
                pictures = [folder / f'{moment}_{name}.bmp' for name in RUNS]
                if any(not picture.exists() or picture.stat().st_size < SMALLEST for picture in pictures):
                    print(f'{track} moment {moment}: a picture is missing', flush=True)
                    continue
                sheet = folder / f'{moment}.ppm'
                result = subprocess.run([PROGRAM, *pictures, sheet], capture_output=True, text=True)
                print(f'{track} moment {moment}: {result.stdout.strip()}{result.stderr.strip()}', flush=True)
                subprocess.run(['sips', '-s', 'format', 'png', sheet, '--out', sheet.with_suffix('.png')], capture_output=True)
                sheet.unlink(missing_ok=True)
    finally:
        set_options([])


if __name__ == '__main__':
    main()
