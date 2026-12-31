"""What the test tools share: the connected device (the emulator, unless ANDROID_SERIAL names another) and its pictures."""
import os
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import ADB, BUILD, run  # noqa: E402  (it tells where the rest is)

SERIAL = os.environ.get('ANDROID_SERIAL', 'emulator-5554')
GAME_FOLDER = '/data/local/tmp/game'  # Data (the PC version's), bin, save and shaders, for runs without the app
APP = 'nl.sasrt.app'
TARGET = '--target=aarch64-linux-android30'  # of the programs for tests: they may use more than the app, which runs on 28
OPTIONS = f'/sdcard/Android/data/{APP}/files/options.txt'  # read at every start of the game


def adb(*arguments):
    result = run(ADB, '-s', SERIAL, *arguments)
    if result.returncode:
        sys.exit(f'adb {arguments[0]}: {result.stdout}{result.stderr}')
    return result.stdout.strip()


def shell(command):
    return adb('shell', command)


def screen_size():
    """Lying: the long side first."""
    width, height = shell('wm size').split()[-1].split('x')
    return max(int(width), int(height)), min(int(width), int(height))


def take_picture(path):
    picture = subprocess.run([str(ADB), '-s', SERIAL, 'exec-out', 'screencap', '-p'], capture_output=True, check=True)
    path.write_bytes(picture.stdout)


def make_sheet(folder, pattern, columns, target, width=680, size=None):
    """All the pictures of a folder on one, numbered from 0 on in their names (pattern: "%02d.png").

    size: of the pictures, when some of them may have another one, as those of an upright screen; those get bars beside them."""
    count = len(list(folder.glob('*' + pathlib.Path(pattern).suffix)))
    columns = min(columns, count)
    rows = -(-count // columns)
    scale = f'scale={width}:-1'
    if size:
        height = width * size[1] // size[0]
        scale = (f'scale={width}:{height}:force_original_aspect_ratio=decrease:eval=frame,'
                 f'pad={width}:{height}:(ow-iw)/2:(oh-ih)/2:eval=frame')
    result = run('ffmpeg', '-v', 'error', '-y', '-reinit_filter', '0', '-start_number', '0', '-i', folder / pattern,
                 '-vf', f'{scale},tile={columns}x{rows}:padding=4', '-frames:v', '1', target)
    print(result.stderr or f'{count} pictures -> {target.relative_to(BUILD.parent)}')
