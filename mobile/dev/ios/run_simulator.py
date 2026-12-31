"""Runs the game in the iOS simulator that is on, without the app, for a number of seconds.

usage: python3 dev/ios/run_simulator.py <PC version's folder> <seconds> [VAR=value ...] [-- game arguments]
Made first: build_guest.py, link_guest_ios.py and build_host_ios.py, each with SASRT_PLATFORM=ios-simulator.
Made: build_ios/ios-simulator/run/run.log. The saved game goes there too: nothing is written in the PC version's folder.
"""
import os
import pathlib
import shutil
import signal
import subprocess
import sys

BUILD = pathlib.Path(__file__).resolve().parents[2] / 'build_ios/ios-simulator'
SHADERS = BUILD.parent.parent / 'build/shaders'
RUN = BUILD / 'run'
PROBLEMS = ('CRASH', 'NOT AVAILABLE', 'STOPPED', 'missing', 'not compiled')


def main():
    own, for_game = sys.argv[1:], ['-noaudio']
    if '--' in own:
        at = own.index('--')
        own, for_game = own[:at], own[at + 1:]
    if len(own) < 2:
        sys.exit(__doc__)
    game, seconds, variables = pathlib.Path(own[0]).expanduser().resolve(), int(own[1]), own[2:]
    save = RUN / 'save'
    save.mkdir(parents=True, exist_ok=True)
    shutil.copytree(SHADERS, RUN / 'shaders', dirs_exist_ok=True)

    given = {'SASRT_SAVE': str(save), 'SASRT_LIBRARIES': str(BUILD / 'justvk'), **dict(text.split('=', 1) for text in variables)}
    environment = {**os.environ, **{f'SIMCTL_CHILD_{name}': value for name, value in given.items()}}
    log = RUN / 'run.log'
    with open(log, 'wb') as out:
        program = subprocess.Popen(['xcrun', 'simctl', 'spawn', 'booted', str(BUILD / 'host/sasrt'), str(game),
                                    str(BUILD / 'game.dylib'), *for_game],
                                   env=environment, stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            code = program.wait(seconds)
        except subprocess.TimeoutExpired:
            os.killpg(program.pid, signal.SIGTERM)
            program.wait()
            code = None
    lines = log.read_text(errors='replace').splitlines()
    print(f'{len(lines)} lines in {log};', 'stopped after the time' if code is None else f'it ended by itself: {code}')
    for line in [line for line in lines if any(word in line for word in PROBLEMS)][:25]:
        print('  ' + line[:300])


if __name__ == '__main__':
    main()
