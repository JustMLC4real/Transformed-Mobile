"""Checks the controllers, on the emulator: imitates some (Android's own `uinput`), and looks in the game's log at what the
game gets of their triggers and the right stick. The app and the game's files must be there already (dev/android/put_app.py).

Not every controller tells its triggers alike:
  own layout     Android knows it, and gives the triggers axes of their own
  like an Xbox   Android doesn't know it: the triggers are on Z and RZ, the right stick on RX and RY
  like a PS4     the same, but the other way around
  as buttons     pressed or not

Before that, pad_buttons_test.cpp checks what the game gets when the player has chosen other buttons.

usage: python test/android/pad_test.py
"""
import json
import pathlib
import re
import shlex
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import CLANGXX, PORT  # noqa: E402  (it tells where the rest is)
from device import ADB, APP, BUILD, SERIAL, adb, run, shell  # noqa: E402

OPTIONS = 'SART_SKIPINTRO=1 SART_TOUCHMODE=mobile SART_FRAMECAP=30 SASRT_SCENE=35 SASRT_SOUND=mute SASRT_PADLOG=1'
SECONDS_TO_START = 9

# Linux' numbers
X, Y, Z, RX, RY, RZ, HAT_X, HAT_Y = 0, 1, 2, 3, 4, 5, 16, 17
KEY, AXIS, SHAKE = 1, 3, 21
LEFT_BUTTON, RIGHT_BUTTON = 312, 313
BUTTONS = [304, 305, 307, 308, 310, 311, 314, 315, 317, 318, LEFT_BUTTON, RIGHT_BUTTON]
BYTE, MIDDLE = (0, 255), 128
SHORT = (-32768, 32767)
STICKS = {X: SHORT, Y: SHORT, HAT_X: (-1, 1), HAT_Y: (-1, 1)}
OWN, UNKNOWN = (0x045E, 0x028E), (0x1234, 0x1)  # maker and product; the first is an Xbox 360's

XBOX_AXES = {**STICKS, RX: SHORT, RY: SHORT, Z: BYTE, RZ: BYTE}
PS4_AXES = {**STICKS, RX: BYTE, RY: BYTE, Z: BYTE, RZ: BYTE}
CENTRED = [AXIS, Z, MIDDLE, AXIS, RZ, MIDDLE]
# name: (maker and product, axes, what it says first, [the right trigger, the left one, the right stick to the right])
PADS = {
    'own layout': (OWN, XBOX_AXES, [], [[AXIS, RZ, 20], [AXIS, RZ, 255], [AXIS, RZ, 0]],
                   [[AXIS, Z, 20], [AXIS, Z, 255], [AXIS, Z, 0]], [[AXIS, RX, 32767], [AXIS, RX, 0]]),
    'like an Xbox': (UNKNOWN, XBOX_AXES, [], [[AXIS, RZ, 20], [AXIS, RZ, 255], [AXIS, RZ, 0]],
                     [[AXIS, Z, 20], [AXIS, Z, 255], [AXIS, Z, 0]], [[AXIS, RX, 32767], [AXIS, RX, 0]]),
    'like a PS4': (UNKNOWN, PS4_AXES, CENTRED, [[AXIS, RY, 20], [AXIS, RY, 255], [AXIS, RY, 0]],
                   [[AXIS, RX, 20], [AXIS, RX, 255], [AXIS, RX, 0]], [[AXIS, Z, 255], [AXIS, Z, MIDDLE]]),
    'as buttons': (UNKNOWN, {**STICKS, Z: BYTE, RZ: BYTE}, CENTRED, [[KEY, RIGHT_BUTTON, 1], [KEY, RIGHT_BUTTON, 0]],
                   [[KEY, LEFT_BUTTON, 1], [KEY, LEFT_BUTTON, 0]], [[AXIS, Z, 255], [AXIS, Z, MIDDLE]]),
}
WANTED = [(0, 1, 0), (1, 0, 0), (0, 0, 1)]  # left trigger, right trigger, right stick: one after the other


def registration(name, product, axes):
    return {'id': 1, 'command': 'register', 'name': name, 'vid': product[0], 'pid': product[1], 'bus': 'bluetooth',
            'ff_effects_max': 4,
            'configuration': [{'type': 100, 'data': [KEY, AXIS, SHAKE]}, {'type': 101, 'data': BUTTONS},
                              {'type': 103, 'data': list(axes)}, {'type': 107, 'data': [80]}],
            'abs_info': [{'code': code, 'info': {'value': 0, 'minimum': least, 'maximum': most, 'fuzz': 0, 'flat': 0,
                                                 'resolution': 0}} for code, (least, most) in axes.items()]}


def log():
    return shell(f'cat /sdcard/Android/data/{APP}/files/run.log')


def try_pad(name):
    """What the game got, each time that it was something else: (left trigger, right trigger, right stick)."""
    product, axes, first, *movements = PADS[name]
    orders = [registration(name, product, axes), {'id': 1, 'command': 'delay', 'duration': 1500}]
    for events in [first, *(event for movement in movements for event in movement)]:
        if events:
            orders += [{'id': 1, 'command': 'inject', 'events': [*events, 0, 0, 0]},
                       {'id': 1, 'command': 'delay', 'duration': 150}]
    before = len(log().splitlines())
    pad = subprocess.Popen([str(ADB), '-s', SERIAL, 'shell', 'uinput -'], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                           text=True)
    pad.stdin.write(''.join(json.dumps(order) + '\n' for order in orders))
    pad.stdin.flush()
    time.sleep(6)
    said = log().splitlines()[before:]
    pad.stdin.close()
    pad.terminate()
    time.sleep(1.5)
    values = [re.findall(r'-?\d+\.\d+', line.split('buttons')[1]) for line in said if 'buttons' in line]
    return [(float(left), float(right), float(x)) for left, right, _, _, x, _ in values]


def chosen_buttons_are_right():
    program = BUILD / 'pad_buttons_test'
    built = run(CLANGXX, '--target=x86_64-linux-android30', '-std=c++17', '-O2', '-static-libstdc++', f'-I{PORT / "host"}',
                PORT / 'test/android/pad_buttons_test.cpp', PORT / 'host/windows/pad_buttons.cpp', '-o', program)
    if built.returncode:
        sys.exit(built.stderr)
    adb('push', program, '/data/local/tmp/')
    result = subprocess.run([str(ADB), '-s', SERIAL, 'shell', f'chmod 755 /data/local/tmp/{program.name}; /data/local/tmp/{program.name}'],
                            capture_output=True, text=True, stdin=subprocess.DEVNULL)
    print(result.stdout.strip())
    return result.returncode == 0


def main():
    wrong = 0 if chosen_buttons_are_right() else 1
    shell(f'am force-stop {APP}; am start -n {APP}/nl.sasrt.game.GameActivity --es options {shlex.quote(OPTIONS)}')
    time.sleep(SECONDS_TO_START)
    for name in PADS:
        got = try_pad(name)
        full = [tuple(round(value) for value in values) for values in got if max(values) > 0.99]
        order = [values for i, values in enumerate(full) if i == 0 or values != full[i - 1]]
        is_let_go = bool(got) and max(map(abs, got[-1])) < 0.01
        is_right = order == WANTED and is_let_go
        print(f'{name}: {"right" if is_right else f"WRONG: {got}"}')
        wrong += not is_right
    shell(f'am force-stop {APP}')
    sys.exit(1 if wrong else 0)


if __name__ == '__main__':
    main()
