"""The game on a device with a 64-bit ARM processor, without the app: with the files of the app that is installed there.
SASRT_FOLDER gives it another folder on the device, for two at the same time.
"""
import os

from device import APP, BUILD, adb, shell

FOLDER = os.environ.get('SASRT_FOLDER', '/data/local/tmp/bare')
PROGRAM = [BUILD / name for name in ('host/sasrt', 'dxvk/libdxvk_d3d9.so', 'game.macho', 'game.macho.map')]
HIGH = ('SASRT_SCENE=100 SART_SHADOWLEVEL=2 SART_SHADOWQUALITY=1 SART_AMBIENTOCCLUSION=1 SART_ANTIALIAS=1 SART_TEXTUREFILTER=2 '
        'SART_TEXTURELEVEL=2 SART_MODELLEVEL=1 SART_WATERLEVEL=2')


def prepare(*more, game=f'/sdcard/Android/data/{APP}/files'):
    shell(f'mkdir -p {FOLDER}/save {FOLDER}/game; cd {FOLDER}/game; ln -sfn {game}/Data Data; '
          f'ln -sfn {game}/ASN_App_PcDx9_Final.exe ASN_App_PcDx9_Final.exe')
    adb('push', '--sync', *PROGRAM, *more, f'{FOLDER}/')
    adb('push', '--sync', BUILD / 'shaders', f'{FOLDER}/game/')
    shell(f'chmod 755 {FOLDER}/sasrt')


def start(variables, seconds):
    """The game, as if for the first time; its log. Without seconds only the chip test, with its result after the log."""
    what = f'{FOLDER}/game {FOLDER}/game.macho -noaudio -touch' if seconds else f'chip {FOLDER}'
    return shell(f'cd {FOLDER} && rm -rf cache save/* result.txt game/parity && env SASRT_DXVK={FOLDER}/libdxvk_d3d9.so '
                 f'SASRT_SAVE={FOLDER}/save SASRT_SIZE=1280x590 {variables} timeout -s KILL {seconds or 60} ./sasrt {what} 2>&1; '
                 f'echo; cat result.txt 2>/dev/null; true')


def tidy():
    shell(f'rm -r {FOLDER}')
