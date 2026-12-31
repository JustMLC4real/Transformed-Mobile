"""The touch buttons, the race screen and the pause menu out of several versions of the iOS app, in the game on the
connected phone: each is made there, and then the options are opened in the pause menu of a race.

usage: ANDROID_SERIAL=<phone> python dev/android/ios_versions.py <file.ipa> [...]
Made: build/ios_versions.png, a row for each version.
"""
import os
import pathlib
import shutil
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
import common  # noqa: E402,F401  (it tells where the rest is)
import art_test  # noqa: E402
import run_game  # noqa: E402
from device import BUILD, TARGET, run, shell  # noqa: E402

WORK = BUILD / 'ios_versions'
NAMES = [path.name for path in run_game.FROM_IOS]
PAUSE = [f'{second},955,92,955,92,0.1' for second in range(30, 36)]  # until the race is there; more do no harm
OPTIONS = '38,340,540,340,540,0.1'
SECONDS, FIRST, SHOWN = 44, 33, 6


def make(ipa, folder):
    os.environ['SASRT_IPA'] = str(ipa)  # (scripts/paths.py)
    shutil.rmtree(WORK / 'sip', ignore_errors=True)
    art_test.make()
    shutil.copytree(art_test.MADE, folder, dirs_exist_ok=True)


def play(name, folder):
    run_game.FROM_IOS = [folder / file for file in NAMES]
    sys.argv = ['run_game', name, str(SECONDS), '--race', '--every', '1', '--size', '1100x505', 'SART_TOUCHMODE=mobile',
                f'SASRT_TOUCH={";".join([*PAUSE, OPTIONS])}']
    run_game.main()
    log = (BUILD / 'runs' / name / 'run.log').read_text(encoding='utf-8')
    return [line for line in log.splitlines() if '_ios.' in line and 'relocation' in line or 'not converted' in line]


def main(ipas):
    art_test.TARGET, art_test.WORK, art_test.MADE = TARGET, WORK, WORK / 'out'
    art_test.build()
    wrong, rows = [], []
    for number, ipa in enumerate(ipas):
        name = f'ios_{number}'
        make(ipa, WORK / name)
        lines = play(name, WORK / name)
        print(pathlib.Path(ipa).name, *(lines or ['is read by the game']), sep='\n  ')
        wrong += lines
        rows += ['-start_number', FIRST, '-t', SHOWN, '-framerate', 1, '-i', BUILD / 'runs' / name / 'sheet/%03d.ppm']
    count = len(rows) // 8
    sheets = ''.join(f'[{i}]scale=360:-1,tile={SHOWN}x1[r{i}];' for i in range(count))
    stack = f'{"".join(f"[r{i}]" for i in range(count))}vstack=inputs={count}' if count > 1 else '[r0]null'
    print(run('ffmpeg', '-v', 'error', '-y', *map(str, rows), '-filter_complex', sheets + stack, '-frames:v', '1',
              WORK.with_suffix('.png')).stderr)
    shell(f'rm -r {art_test.ON_DEVICE}')
    sys.exit(1 if wrong else 0)


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
