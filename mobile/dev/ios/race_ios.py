"""Runs the same race of computer drivers on the iPhone or iPad on the cable, and tells how fast it goes: for comparing.

usage: python3 dev/ios/race_ios.py [--track 0,0] [--seconds 60] [--from 40] [--shot <file.png>] [words for options.txt ...]
Such words are SASRT_RENDERER=justvk (JustMTL draws by itself). The options of the app are emptied again at the end.
Needs ios_device.c built, and Apple's image for developers mounted with it.
"""
import argparse
import pathlib
import re
import subprocess
import time

BUILD = pathlib.Path(__file__).resolve().parents[2] / 'build_ios'
APP = 'nl.sasrt.test'
FRAMES = re.compile(r'^\s*([\d.]+) +\d+  frames: \d+ \(([\d.]+) a second\), the chip busy ([\d.]+) ms', re.M)


def device(*arguments):
    result = subprocess.run([str(BUILD / 'ios_device'), *map(str, arguments)], capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(result.stderr)


def set_options(words):
    path = BUILD / 'options.txt'
    path.write_text(' '.join(words) + ' \n')
    device('push', APP, path, 'options.txt')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--track', default='0,0')
    parser.add_argument('--seconds', type=int, default=60)
    parser.add_argument('--from', dest='first', type=int, default=40)
    parser.add_argument('--shot')
    parser.add_argument('words', nargs='*')
    arguments = parser.parse_args()
    set_options(arguments.words)
    try:
        device('start', APP, f'SART_AUTORACE={arguments.track}', 'SART_SEED=5', 'SART_SKIPINTRO=1')
        time.sleep(arguments.seconds)
        if arguments.shot:
            device('shot', arguments.shot)
        log = BUILD / 'logs/race.log'
        log.parent.mkdir(exist_ok=True)
        device('pull', APP, 'run.log', log)
    finally:
        set_options([])
    text = log.read_text(errors='replace')
    seen = [(float(rate), float(busy)) for at, rate, busy in FRAMES.findall(text) if float(at) >= arguments.first]
    rates, busy = zip(*seen) if seen else ((0,), (0,))
    print(f'{sum(rates) / len(rates):5.1f} frames a second, the chip {sum(busy) / len(busy):5.1f} ms'
          f'  ({len(seen)} looks)  {" ".join(arguments.words)}')
    for line in sorted({line for line in text.splitlines() if re.search('CRASH|NOT AVAILABLE|did not do', line)})[:5]:
        print('  ' + line[:200])


if __name__ == '__main__':
    main()
