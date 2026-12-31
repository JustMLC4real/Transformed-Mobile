"""Checks, on the emulator, that the race's screen goes along with what the player steers with: a controller has the Windows
version's screen, a touch brings the chosen one back, and without the controller the game pauses. Makes a picture of each
step, to look at: build/play/screen_<layout>_<event>.png. The app and the game's files must be there (dev/android/put_app.py).

usage: python test/android/screen_test.py [mobile|windows] [event, "pp,0"]
"""
import json
import pathlib
import shlex
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
import common  # noqa: E402,F401  (it tells where the rest is)
from device import ADB, APP, BUILD, SERIAL, make_sheet, shell, take_picture  # noqa: E402
from pad_test import AXIS, KEY, PADS, RZ, log, registration  # noqa: E402

VERY_LOW = ('SASRT_SCENE=35 SART_FRAMECAP=30 SART_SHADOWLEVEL=-1 SART_LIGHTLEVEL=0 SART_AMBIENTOCCLUSION=0 SART_ANTIALIAS=0 '
            'SART_TEXTUREFILTER=0 SART_TEXTURELEVEL=1 SART_MODELLEVEL=-1 SART_WATERLEVEL=0')
RACE = 'SART_SKIPINTRO=1 SART_SEED=5 SART_AUTOHUD=1 SART_UNLOCKALL=1 SART_AUTORACE=0,0 SASRT_SOUND=mute SART_GIVE=0,3;0,3;0,3'
SECONDS_TO_RACE = 30
A = 304
# on the emulator's screen, 2400 x 1080
MIDDLE_OF_ROAD, OK = '1200 700', '1200 628'
RESUME = {'mobile': '1200 400', 'windows': '560 627'}


class Pad:
    """An imitated controller, connected until it goes."""

    def __init__(self):
        product, axes, *_ = PADS['own layout']
        self.orders = subprocess.Popen([str(ADB), '-s', SERIAL, 'shell', 'uinput -'], stdin=subprocess.PIPE,
                                       stdout=subprocess.DEVNULL, text=True)
        self.send(registration('own layout', product, axes))

    def send(self, order):
        self.orders.stdin.write(json.dumps(order) + '\n')
        self.orders.stdin.flush()

    def move(self, *event):
        self.send({'id': 1, 'command': 'inject', 'events': [*event, 0, 0, 0]})

    def go(self):
        self.orders.stdin.close()
        self.orders.terminate()


def main():
    layout = sys.argv[1] if len(sys.argv) > 1 else 'mobile'
    event = sys.argv[2] if len(sys.argv) > 2 else 'pp,0'
    folder = BUILD / 'play' / f'screen_{layout}_{event.replace(",", "_")}'
    folder.mkdir(parents=True, exist_ok=True)
    for picture in folder.glob('*.png'):
        picture.unlink()
    taken = []

    def look(name, wait=1.2):
        time.sleep(wait)
        take_picture(folder / f'{len(taken)}.png')
        taken.append(name)

    pad = Pad()
    options = f'{VERY_LOW} {RACE} SART_TOUCHMODE={layout} SART_AUTOEVENT={event}'
    shell(f'am force-stop {APP}; am start -n {APP}/nl.sasrt.game.GameActivity --es options {shlex.quote(options)}')
    time.sleep(SECONDS_TO_RACE)
    look('connected, nothing pressed')
    shell(f'input tap {MIDDLE_OF_ROAD}')
    look('touched')
    pad.move(AXIS, RZ, 255)
    look('trigger')
    shell(f'input tap {MIDDLE_OF_ROAD}')
    look('touched while the trigger is held')
    pad.move(AXIS, RZ, 0)
    pad.move(KEY, A, 1)
    pad.move(KEY, A, 0)
    look('button')
    pad.go()
    look('gone', 3)
    shell(f'input tap {OK}; sleep 1; input tap {RESUME[layout]}')
    look('resumed', 2)
    look('a moment later')
    make_sheet(folder, '%d.png', 4, folder.with_suffix('.png'))
    print('\n'.join(f'{i}: {name}' for i, name in enumerate(taken)))
    crashed = [line for line in log().splitlines() if 'CRASH' in line]
    print('\n'.join(crashed) or 'no crash')
    sys.exit(1 if crashed else 0)


if __name__ == '__main__':
    main()
