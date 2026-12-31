"""Has the makers of graphics chips translate the game's programs: Arm's own translator for each Mali, Qualcomm's for
Adreno, Imagination's for PowerVR, and AMD's for the RDNA 3 that Samsung's newer Xclipse chips have. A phone's driver
has the same kind of translator, so what is refused here is likely to be refused there. It says nothing about the
picture, and a phone with an older driver may still refuse what these take.

usage: python dev/android/translators.py collect [--as <phone>] [cup,track ...]     drives races as phones with a different set of
                                       programs (all of them, on all tracks), and fetches those as their drivers would get them
       python dev/android/translators.py arm <malioc.exe> [chip ...]     (Arm Performance Studio)
       python dev/android/translators.py qualcomm <aoc.exe> [chip ...]   (Adreno GPU Offline Compiler)
       python dev/android/translators.py amd <rga.exe> [chip ...]        (Radeon GPU Analyzer)
       python dev/android/translators.py imagination <ProfilingCompilerCLIWrapper.exe> [number ...]     (Profiling Compilers)
ANDROID_SERIAL names a device with a 64-bit ARM processor. PROGRAMS names a folder with other programs for all chips, such
as build/shader_test_out: every program of the game, as JustVK makes them (test/shader_test.py). With EVERY=<n> each chip
gets one of so many, and the next chip the next one.
"""
import collections
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

import bare_game
from device import ADB, BUILD, SERIAL, run, shell
from phones import PHONES

PROGRAMS = BUILD / 'programs'
# Whose programs a chip gets, for a driver takes only what it offers. The first two have the samplers in slots, the others
# look them up in a table; the last one's blend by two colours.
OLD_MALI, POWERVR = 'Mali-G52-MC2-49.1.0', 'PowerVR-Rogue-GE8300-1.598.191'
ADRENO, NEW_MALI = 'Adreno-740-0.676.1', 'Mali-G57-49.1.0'
GIVEN, EVERY = os.environ.get('PROGRAMS'), int(os.environ.get('EVERY') or 1)
TRACKS = [f'{cup},{track}' for cup in range(5) for track in range(4)]
SECONDS = int(os.environ.get('SECONDS_A_RACE') or 60)  # (a phone needs 40)
MALIS = ('Mali-G31', 'Mali-G52', 'Mali-G72', 'Mali-G76', 'Mali-G57', 'Mali-G78', 'Mali-G610', 'Mali-G615', 'Mali-G720', 'Mali-G1')
BIFROST = {'Mali-G31', 'Mali-G51', 'Mali-G52', 'Mali-G71', 'Mali-G72', 'Mali-G76'}  # these get their samplers in slots
# By Imagination's numbers: the GE8300, GE8320 and GM9445 of cheap phones, and the BXM-8-256 and BXM-4-64 after them
POWERVRS = ('22.30.54.25', '22.67.54.30', '22.87.104.18', '24.50.208.504', '35.3.408.101', '36.52.104.182')
NO_TABLE = set(POWERVRS) - {'35.3.408.101'}  # these get their samplers in slots too
ADRENOS = ('a608', 'a640', 'a650', 'a660', 'a730', 'a740', 'a750', 'a830', 'a840', 'a850')  # (2.0 knows only the 650 to 740)
KINDS = {'vert': 'vertex', 'frag': 'fragment', 'comp': 'compute'}


def collect(names, tracks):
    PROGRAMS.mkdir(exist_ok=True)
    phones = [PHONES / f'{name}.txt' for name in names]
    bare_game.prepare(*phones)
    for phone in phones:
        folder = f'{bare_game.FOLDER}/programs'
        shell(f'rm -rf {folder}; mkdir -p {folder}')
        shutil.rmtree(PROGRAMS / phone.stem, ignore_errors=True)
        for track in tracks:
            bare_game.start(f'SASRT_PHONE={bare_game.FOLDER}/{phone.name} SASRT_PROGRAMS={folder} SART_AUTORACE={track} '
                            f'SART_AUTOHUD=1 SART_SKIPINTRO=1 {bare_game.HIGH}', SECONDS)
        run(ADB, '-s', SERIAL, 'pull', folder, PROGRAMS / phone.stem)
        shell(f'rm -r {folder}')
        print(phone.stem, len(list((PROGRAMS / phone.stem).glob('*.spv'))), 'programs', flush=True)
    bare_game.tidy()


def programs_of(phone, turn):
    """turn: counts the chips up."""
    return sorted((pathlib.Path(GIVEN).resolve() if GIVEN else PROGRAMS / phone).glob('*.spv'))[turn % EVERY::EVERY]


def translate(commands):
    """What each refused program was refused for, by how many."""
    def refusal(command):
        said = subprocess.run(command, capture_output=True, text=True, errors='replace')
        text = said.stdout + said.stderr
        errors = re.findall(r'(?i)^.*(?:error|failed).*$', text, flags=re.M)
        return errors[0].strip()[:160] if errors else f'ended with {said.returncode}' if said.returncode else ''

    def one(command):  # (AMD's fails now and then on a busy computer, without a reason; what is really refused is so twice)
        return refusal(command) and refusal(command)

    with concurrent.futures.ThreadPoolExecutor(12) as workers:
        return collections.Counter(filter(None, workers.map(one, commands)))


def tell(chip, count, refused):
    print(f'{chip}: {count} programs, {sum(refused.values())} refused', flush=True)
    for error, times in refused.most_common(4):
        print(f'    {times} x {error}')


def arm(tool, chips):
    for turn, chip in enumerate(chips or MALIS):
        programs = programs_of(OLD_MALI if chip in BIFROST else NEW_MALI, turn)
        tell(chip, len(programs), translate(
            [tool, '--vulkan', '--spirv', '-c', chip, f'--{KINDS[path.suffixes[-2][1:]]}', '-n', 'main', path] for path in programs))


def amd(tool, chips):
    programs = programs_of(ADRENO, 0)
    for chip in chips or ('gfx1103',):
        with tempfile.TemporaryDirectory() as folder:
            tell(chip, len(programs), translate(
                [tool, '-s', 'vk-spv-offline', '-c', chip, '--isa', f'{folder}/{number}.txt', f'--{path.suffixes[-2][1:]}', path]
                for number, path in enumerate(programs)))


def qualcomm(tool, chips):
    def one(command):
        said = subprocess.run(command, capture_output=True, text=True, errors='replace')
        text = said.stdout + said.stderr
        if 'Shader Stats' in text:
            return ''
        # (its usual heading left out)
        lines = [line.strip() for line in text.splitlines() if line.strip() and not re.search('Adreno Offline|^ *-+$|Version', line)]
        return ' / '.join(lines[:3])[:240] or f'ended with {said.returncode}'

    for turn, chip in enumerate(chips or ADRENOS):
        programs = programs_of(ADRENO, turn)
        with concurrent.futures.ThreadPoolExecutor(12) as workers:
            tell(chip, len(programs), collections.Counter(filter(None, workers.map(
                lambda path: one([tool, f'-arch={chip}', '-api=Vulkan', path]), programs))))


def imagination(tool, chips):
    tool = pathlib.Path(tool).resolve()

    def one(chip, folder, path):
        try:
            said = subprocess.run([tool, '-a', 'spv', '-b', chip, '-p', tool.parent, '-i', path], cwd=folder, capture_output=True,
                                  text=True, errors='replace', timeout=60)
        except subprocess.TimeoutExpired:  # (as with SPV_KHR_float_controls2)
            return 'no end to it'
        report = pathlib.Path(folder) / f'{path.name}.json'
        # (it always ends as if all went well: the report tells)
        outcome = re.search(r'"output" : "(.*?)"', report.read_text(errors='replace'), flags=re.S) if report.exists() else None
        outcome = outcome[1].strip() if outcome else (said.stdout + said.stderr).strip()[-160:] or 'no answer'
        return '' if outcome == 'Success' else outcome[:160]

    for turn, chip in enumerate(chips or POWERVRS):
        programs = programs_of(POWERVR if chip in NO_TABLE else ADRENO, turn)
        with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(12) as workers:
            tell(chip, len(programs), collections.Counter(filter(None, workers.map(lambda path: one(chip, folder, path), programs))))


if __name__ == '__main__':
    if sys.argv[1:2] == ['collect']:
        is_one = sys.argv[2:3] == ['--as']
        collect(sys.argv[3:4] if is_one else (OLD_MALI, POWERVR, ADRENO, NEW_MALI), sys.argv[4 if is_one else 2:] or TRACKS)
    elif sys.argv[1:2] in (['arm'], ['qualcomm'], ['amd'], ['imagination']) and len(sys.argv) > 2:
        {'arm': arm, 'qualcomm': qualcomm, 'amd': amd, 'imagination': imagination}[sys.argv[1]](sys.argv[2], sys.argv[3:])
    else:
        sys.exit(__doc__)
