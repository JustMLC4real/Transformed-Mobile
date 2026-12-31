"""Runs the test of the graphics chip (host/chip) on the device, without the app, and shows what it found.

usage: python dev/android/run_chip.py [VAR=value ...]     such as SASRT_FAULT=<name> (host/driver/faults.cpp)
"""
import shlex
import sys
import time

from device import BUILD, adb, shell

FOLDER = '/data/local/tmp/justvk_chip'
SECONDS = 40


def main():
    variables = [f'SASRT_LIBRARIES={FOLDER}', *sys.argv[1:]]
    shell(f'mkdir -p {FOLDER}/save; rm -f {FOLDER}/result.txt')
    adb('push', '--sync', BUILD / 'host/sasrt', BUILD / 'justvk/libjustvk.so', BUILD / 'dxvk/libdxvk_d3d9.so', f'{FOLDER}/')
    start = time.time()
    log = shell(f'cd {FOLDER} && chmod 755 sasrt && env {" ".join(map(shlex.quote, variables))} '
                f'timeout -s KILL {SECONDS} ./sasrt chip {FOLDER} 2>&1')
    (BUILD / 'logs/chip.log').write_text(log or '', encoding='utf-8')
    print(shell(f'cat {FOLDER}/result.txt').strip().replace('\n', '  '))
    print(f'{time.time() - start:.1f} s')


if __name__ == '__main__':
    main()
