"""Checks how the touch buttons understand swipes: the item button's (TouchSwipe) and the drift button's for stunts (StuntSwipe).

usage: python test/swipe_test.py
"""
import pathlib
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'scripts'))
from common import BUILD, CLANGXX, run  # noqa: E402  (it tells where the rest is)
from device import SERIAL, ADB, adb  # noqa: E402

FOLDER = '/data/local/tmp/sasrt_test'
TESTS = ('touch_swipe_test', 'stunt_swipe_test')


def passes(name):
    built = run(CLANGXX, '--target=x86_64-linux-android30', '-std=c++17', '-O2', '-Wall', '-static-libstdc++',
                PORT / f'test/{name}.cpp', '-o', BUILD / name)
    if built.returncode:
        sys.exit(built.stderr)
    adb('push', BUILD / name, f'{FOLDER}/')
    result = subprocess.run([str(ADB), '-s', SERIAL, 'shell', f'chmod 755 {FOLDER}/{name}; {FOLDER}/{name}'],
                            capture_output=True, text=True, stdin=subprocess.DEVNULL)
    print(result.stdout)
    return result.returncode == 0


def main():
    adb('shell', f'mkdir -p {FOLDER}')
    results = [passes(name) for name in TESTS]
    print('all right' if all(results) else 'WRONG')
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
