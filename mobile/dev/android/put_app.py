"""Puts what was just changed in the emulator, as the app that the shared one becomes on a player's device: with the icon of
the iOS version. The game's files stay as they are.

usage: python dev/android/put_app.py [filter]     (filter: which of the game's source files to compile first, see build_guest.py)
"""
import sys

from device import BUILD, adb, run
from common import PORT


def script(name, *arguments, must_say=''):
    result = run(sys.executable, PORT / 'scripts' / name, *arguments)
    if result.returncode or must_say not in result.stdout:
        sys.exit(result.stdout + result.stderr)
    print(result.stdout.strip().splitlines()[-1])


def main():
    if len(sys.argv) > 1:
        script('build_guest.py', sys.argv[1], '-v', must_say=' 0 failed')
        script('android/link_guest.py', must_say='0 errors')
    script('android/build_apk.py')
    print(adb('install', '-r', '-d', BUILD / 'apk/work/own_icon0.apk'))


if __name__ == '__main__':
    main()
