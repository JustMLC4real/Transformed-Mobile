"""Has the makers of graphics chips translate the game's programs: Arm's own translator for each Mali, and AMD's for the
RDNA 3 that Samsung's newer Xclipse chips have. A phone's driver has the same kind of translator, so what is refused here
is likely to be refused there. It says nothing about the picture.

usage: python dev/translators.py collect [cup,track ...]    drives races as phones with a different set of programs, and
                                                            fetches the programs as their drivers would get them
       python dev/translators.py arm <malioc.exe> [chip ...]     (Arm Performance Studio)
       python dev/translators.py amd <rga.exe> [chip ...]        (Radeon GPU Analyzer)
ANDROID_SERIAL names a device with a 64-bit ARM processor.
"""
import collections
import concurrent.futures
import re
import shutil
import subprocess
import sys
import tempfile

import bare_game
from device import ADB, BUILD, SERIAL, run, shell
from phones import PHONES

PROGRAMS = BUILD / 'programs'
AS = ('Mali-G52-MC2-49.1.0', 'Mali-G57-49.1.0', 'Xclipse-550-25.3.21')
TRACKS = ('2,1', '4,1', '0,0')
MALIS = ('Mali-G31', 'Mali-G52', 'Mali-G72', 'Mali-G76', 'Mali-G57', 'Mali-G78', 'Mali-G610', 'Mali-G615', 'Mali-G720', 'Mali-G1')
BIFROST = {'Mali-G31', 'Mali-G51', 'Mali-G52', 'Mali-G71', 'Mali-G72', 'Mali-G76'}  # these get their samplers in slots
KINDS = {'vert': 'vertex', 'frag': 'fragment', 'comp': 'compute'}


def collect(tracks):
    PROGRAMS.mkdir(exist_ok=True)
    phones = [PHONES / f'{name}.txt' for name in AS]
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


if __name__ == '__main__':
    if sys.argv[1:2] == ['collect']:
        collect(sys.argv[2:] or TRACKS)
    elif sys.argv[1:2] in (['arm'], ['amd']) and len(sys.argv) > 2:
        (arm if sys.argv[1] == 'arm' else amd)(sys.argv[2], sys.argv[3:])
    else:
        sys.exit(__doc__)
