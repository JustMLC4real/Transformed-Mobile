"""Plays the app on the device by touch, with a picture after each step, all of them on one sheet: build/play/<name>.png.

usage: python dev/android/play.py <name> [--options "VAR=value ..."] [--columns N] step...
A step is one of these, with the seconds to wait after it behind a colon (1 when left out):
  start                the app's start screen
  tap,x,y              places are in thousandths of the screen's width and height
  swipe,x,y,x2,y2
  back                 Android's back key
  wait
such as: python play.py menu start:3 tap,167,768:20 back
--options: what the game reads at its start ("" for none)
"""
import argparse
import shutil
import time

from device import APP, BUILD, OPTIONS, make_sheet, screen_size, shell, take_picture


def do_step(step, size):
    kind, *numbers = step.split(',')
    places = [int(number) * size[index % 2] // 1000 for index, number in enumerate(numbers)]
    if kind == 'start':
        shell(f'am start -n {APP}/nl.sasrt.LauncherActivity')
    elif kind == 'tap':
        shell('input tap {} {}'.format(*places))
    elif kind == 'swipe':
        shell('input swipe {} {} {} {} 600'.format(*places))
    elif kind == 'back':
        shell('input keyevent BACK')
    elif kind != 'wait':
        raise SystemExit(f'no such step: {step}')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('name')
    parser.add_argument('steps', nargs='+')
    parser.add_argument('--options')
    parser.add_argument('--columns', type=int, default=4)
    arguments = parser.parse_intermixed_args()

    if arguments.options is not None:
        shell(f"am force-stop {APP}; echo '{arguments.options}' > {OPTIONS}")
    folder = BUILD / 'play' / arguments.name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)

    size = screen_size()
    for number, step in enumerate(arguments.steps):
        action, _, seconds = step.partition(':')
        do_step(action, size)
        time.sleep(float(seconds or 1))
        take_picture(folder / f'{number:02}.png')
    make_sheet(folder, '%02d.png', arguments.columns, folder.with_suffix('.png'), size=size)


if __name__ == '__main__':
    main()
