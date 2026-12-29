"""Has the makers of graphics chips translate the game's programs: Arm's own translator for each Mali, Qualcomm's for
Adreno, Imagination's for PowerVR, and AMD's for the RDNA 3 that Samsung's newer Xclipse chips have. A phone's driver has the same kind of translator, so what is refused here
is likely to be refused there. It says nothing about the picture.

usage: python dev/translators.py collect [--as <phone>] [cup,track ...]     drives races as phones with a different set of
                                       programs (all of them, on all tracks), and fetches those as their drivers would get them
       python dev/translators.py arm <malioc.exe> [chip ...]     (Arm Performance Studio)
       python dev/translators.py qualcomm <aoc.exe> [chip ...]   (Adreno GPU Offline Compiler)
       python dev/translators.py amd <rga.exe> [chip ...]        (Radeon GPU Analyzer)
       python dev/translators.py imagination <ProfilingCompilerCLIWrapper.exe> [number ...]     (Profiling Compilers)
ANDROID_SERIAL names a device with a 64-bit ARM processor.
"""
import collections
import concurrent.futures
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
# With the samplers in slots; as usual; with a few extensions more; and with programs that blend by two colours
AS = ('Mali-G52-MC2-49.1.0', 'Mali-G57-49.1.0', 'Xclipse-550-25.3.21', 'Adreno-740-0.676.1')
TRACKS = [f'{cup},{track}' for cup in range(5) for track in range(4)]
MALIS = ('Mali-G31', 'Mali-G52', 'Mali-G72', 'Mali-G76', 'Mali-G57', 'Mali-G78', 'Mali-G610', 'Mali-G615', 'Mali-G720', 'Mali-G1')
BIFROST = {'Mali-G31', 'Mali-G51', 'Mali-G52', 'Mali-G71', 'Mali-G72', 'Mali-G76'}  # these get their samplers in slots
# By Imagination's numbers: the GE8300, GE8320 and GM9445 of cheap phones, and the BXM-8-256 and BXM-4-64 after them
POWERVRS = ('22.30.54.25', '22.67.54.30', '22.87.104.18', '24.50.208.504', '35.3.408.101', '36.52.104.182')
ADRENOS = ('a608', 'a640', 'a650', 'a660', 'a730', 'a740', 'a750', 'a830', 'a840', 'a850')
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
                            f'SART_AUTOHUD=1 SART_SKIPINTRO=1 {bare_game.HIGH}', 60)
        run(ADB, '-s', SERIAL, 'pull', folder, PROGRAMS / phone.stem)
        shell(f'rm -r {folder}')
        print(phone.stem, len(list((PROGRAMS / phone.stem).glob('*.spv'))), 'programs', flush=True)
    bare_game.tidy()


def translate(commands):
    """What each refused program was refused for, by how many."""
    def one(command):
        said = subprocess.run(command, capture_output=True, text=True, errors='replace')
        text = said.stdout + said.stderr
        errors = re.findall(r'(?i)^.*(?:error|failed).*$', text, flags=re.M)
        return errors[0].strip()[:160] if said.returncode or errors else ''

    with concurrent.futures.ThreadPoolExecutor(12) as workers:
        return collections.Counter(filter(None, workers.map(one, commands)))


def tell(chip, count, refused):
    print(f'{chip}: {count} programs, {sum(refused.values())} refused', flush=True)
    for error, times in refused.most_common(4):
        print(f'    {times} x {error}')


def arm(tool, chips):
    for chip in chips or MALIS:
        programs = sorted((PROGRAMS / AS[0 if chip in BIFROST else 1]).glob('*.spv'))
        tell(chip, len(programs), translate(
            [tool, '--vulkan', '--spirv', '-c', chip, f'--{KINDS[path.suffixes[0][1:]]}', '-n', 'main', path] for path in programs))


def amd(tool, chips):
    programs = sorted((PROGRAMS / AS[2]).glob('*.spv'))
    for chip in chips or ('gfx1103',):
        with tempfile.TemporaryDirectory() as folder:
            tell(chip, len(programs), translate(
                [tool, '-s', 'vk-spv-offline', '-c', chip, '--isa', f'{folder}/{number}.txt', f'--{path.suffixes[0][1:]}', path]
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

    programs = sorted((PROGRAMS / AS[3]).glob('*.spv'))
    for chip in chips or ADRENOS:
        with concurrent.futures.ThreadPoolExecutor(12) as workers:
            tell(chip, len(programs), collections.Counter(filter(None, workers.map(
                lambda path: one([tool, f'-arch={chip}', '-api=Vulkan', path]), programs))))


def imagination(tool, chips):
    tool = pathlib.Path(tool).resolve()

    def one(chip, folder, path):
        said = subprocess.run([tool, '-a', 'spv', '-b', chip, '-p', tool.parent, '-i', path], cwd=folder, capture_output=True,
                              text=True, errors='replace')
        report = pathlib.Path(folder) / f'{path.name}.json'
        # (it always ends as if all went well: the report tells)
        outcome = re.search(r'"output" : "(.*?)"', report.read_text(errors='replace'), flags=re.S) if report.exists() else None
        outcome = outcome[1].strip() if outcome else (said.stdout + said.stderr).strip()[-160:] or 'no answer'
        return '' if outcome == 'Success' else outcome[:160]

    for chip in chips or POWERVRS:
        is_rogue = int(chip.split('.')[0]) < 35  # these can't look a sampler up either
        programs = sorted((PROGRAMS / AS[0 if is_rogue else 1]).glob('*.spv'))
        with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(12) as workers:
            tell(chip, len(programs), collections.Counter(filter(None, workers.map(lambda path: one(chip, folder, path), programs))))


if __name__ == '__main__':
    if sys.argv[1:2] == ['collect']:
        is_one = sys.argv[2:3] == ['--as']
        collect(sys.argv[3:4] if is_one else AS, sys.argv[4 if is_one else 2:] or TRACKS)
    elif sys.argv[1:2] in (['arm'], ['qualcomm'], ['amd'], ['imagination']) and len(sys.argv) > 2:
        {'arm': arm, 'qualcomm': qualcomm, 'amd': amd, 'imagination': imagination}[sys.argv[1]](sys.argv[2], sys.argv[3:])
    else:
        sys.exit(__doc__)
