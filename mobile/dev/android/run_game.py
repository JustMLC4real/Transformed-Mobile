"""Runs the game on the device without the app, for a number of seconds, and fetches the pictures it saved.

usage: python dev/android/run_game.py <name> <seconds> [--race] [--size WxH] [--every N] [--from A] [--to B] [VAR=value ...]
                              [-- game arguments]
  --race       straight into the test race (a taxi race with touch controls, always the same)
  --size       the size of the picture (1386x636, the shape of a phone's screen)
  --every      a picture every so many seconds (2)
  --from, --to which of the pictures go on the sheet
Made: build/runs/<name>/ (run.log and the pictures) and build/runs/<name>.png, all of them on one sheet.
"""
import argparse
import shlex
import shutil
import sys

from device import ADB, BUILD, GAME_FOLDER, adb, make_sheet, run, SERIAL, shell

PROGRAM = [BUILD / 'host/sasrt', BUILD / 'game.so', BUILD / 'game.so.map', BUILD / 'justvk/libjustvk.so',
           BUILD / 'dxvk/libdxvk_d3d9.so']
FROM_IOS = [BUILD / name for name in ('touch_ios.tex', 'hud_ios.bin', 'intro_ios.bin', 'pause_ios.bin')]  # test/art_test.py
RACE = ['SART_AUTORACE=2,1', 'SART_AUTOHUD=1', 'SART_SEED=5', 'SART_SKIPINTRO=1', 'SART_SHADOWLEVEL=2', 'SART_SHADOWQUALITY=1']


def read_arguments():
    own, _, for_game = ' '.join(map(shlex.quote, sys.argv[1:])).partition(' -- ')
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('name')
    parser.add_argument('seconds', type=int)
    parser.add_argument('variables', nargs='*')
    parser.add_argument('--race', action='store_true')
    parser.add_argument('--size', default='1386x636')
    parser.add_argument('--every', type=float, default=2)
    parser.add_argument('--from', dest='first', type=int, default=0)
    parser.add_argument('--to', dest='last', type=int)
    arguments = parser.parse_intermixed_args(shlex.split(own))
    arguments.for_game = for_game or '-noaudio' + (' -touch' if arguments.race else '')
    return arguments


def start(arguments):
    variables = [f'SASRT_LIBRARIES={GAME_FOLDER}/bin', f'SASRT_SIZE={arguments.size}',
                 f'SASRT_SHOTS={arguments.every}', *(RACE if arguments.race else []), *arguments.variables]
    shell(f'mkdir -p {GAME_FOLDER}/bin; rm -f {GAME_FOLDER}/save/shot_*.ppm')
    adb('push', '--sync', *PROGRAM, f'{GAME_FOLDER}/bin/')
    adb('push', '--sync', *(path for path in FROM_IOS if path.exists()), f'{GAME_FOLDER}/')
    adb('push', '--sync', BUILD / 'shaders', f'{GAME_FOLDER}/')  # (shader_variants.py and make_shaders.py)
    command = (f'cd {GAME_FOLDER} && chmod 755 bin/sasrt && env {" ".join(map(shlex.quote, variables))} '
               f'timeout -s KILL {arguments.seconds} bin/sasrt {GAME_FOLDER} {GAME_FOLDER}/bin/game.so '
               f'{arguments.for_game} 2>&1')
    return run(ADB, '-s', SERIAL, 'shell', command, encoding='utf-8').stdout


def main():
    arguments = read_arguments()
    folder = BUILD / 'runs' / arguments.name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)

    log = start(arguments)
    (folder / 'run.log').write_text(log, encoding='utf-8')
    print(log.strip().splitlines()[-1][:160] if log.strip() else 'nothing in the log')
    for word in ('CRASH', 'NOT AVAILABLE', 'STOPPED', 'not compiled'):
        for line in sorted({line for line in log.splitlines() if word in line})[:5]:
            print('  ' + line[:200])

    adb('pull', f'{GAME_FOLDER}/save/.', folder)
    pictures = sorted(folder.glob('shot_*.ppm'))
    chosen = pictures[arguments.first:arguments.last]
    sheet = folder / 'sheet'
    sheet.mkdir()
    for number, path in enumerate(chosen):
        shutil.copy2(path, sheet / f'{number:03}.ppm')
    print(len(pictures), 'pictures')
    if chosen:
        make_sheet(sheet, '%03d.ppm', 4, folder.with_suffix('.png'))


if __name__ == '__main__':
    main()
