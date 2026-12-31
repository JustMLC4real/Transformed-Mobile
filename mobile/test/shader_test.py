"""Checks the shader translator of the game's own Vulkan part (host/justvk/shader): it takes every shader the game was seen
to use, and Vulkan's own checker looks at what comes out.

The shaders are the game's, so they are not here: play with DXVK_SHADER_DUMP_PATH=/data/local/tmp/game/dump on the emulator
and DXVK as the renderer, and this fetches them from there the first time.

usage: python test/shader_test.py [fetch]     (fetch: get them again)
"""
import collections
import concurrent.futures
import pathlib
import re
import shutil
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'scripts'))
from common import BUILD, CLANGXX, NDK, WORKERS, include, run  # noqa: E402  (it tells where the rest is)
from device import GAME_FOLDER, adb, shell  # noqa: E402

SEEN = BUILD / 'shaders_seen'
MADE = BUILD / 'shader_test_out'
PROGRAM = BUILD / 'shader_test'
ON_DEVICE = '/data/local/tmp/shader_test'
TARGET = '--target=x86_64-linux-android30'  # the emulator's
CHECKER = NDK / 'shader-tools/windows-x86_64/spirv-val.exe'


def must(result):
    if result.returncode:
        sys.exit(result.stdout + result.stderr)


def fetch():
    shell(f'cd {GAME_FOLDER}/dump && tar cf {ON_DEVICE}.tar *.sm3_dxbc')
    SEEN.mkdir(parents=True, exist_ok=True)
    adb('pull', f'{ON_DEVICE}.tar', SEEN)
    shell(f'rm {ON_DEVICE}.tar')
    must(run('tar', 'xf', 'shader_test.tar', cwd=SEEN))
    (SEEN / 'shader_test.tar').unlink()


def build():
    must(run(CLANGXX, TARGET, '-std=c++17', '-O2', '-Wall', *include(PORT / 'host/justvk', PORT / 'third_party/dxvk/include/spirv/include'),
             *(PORT / 'host/justvk/shader').glob('*.cpp'), PORT / 'test/shader_test.cpp', '-static-libstdc++', '-o', PROGRAM))


def translate():
    shell(f'rm -rf {ON_DEVICE}; mkdir -p {ON_DEVICE}/out')
    adb('push', PROGRAM, SEEN, f'{ON_DEVICE}/')
    said = shell(f'chmod 755 {ON_DEVICE}/shader_test; {ON_DEVICE}/shader_test {ON_DEVICE}/{SEEN.name} {ON_DEVICE}/out; true')
    print(said[-3000:])
    shutil.rmtree(MADE, ignore_errors=True)
    MADE.mkdir(parents=True)
    shell(f'cd {ON_DEVICE} && tar cf out.tar out')
    adb('pull', f'{ON_DEVICE}/out.tar', MADE)
    must(run('tar', 'xf', 'out.tar', '--strip-components=1', cwd=MADE))
    return ' 0 not translated' in said


def check(path):
    result = run(CHECKER, '--target-env', 'vulkan1.1', path)
    return path.name, (result.stdout + result.stderr).strip()


def main():
    if 'fetch' in sys.argv[1:] or not SEEN.exists():
        fetch()
    build()
    is_right = translate()
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        wrong = [(name, said) for name, said in pool.map(check, sorted(MADE.glob('*.spv'))) if said]
    kinds = collections.Counter(re.sub(r"'?\d+'?(\[%\w+\])?", 'N', said.splitlines()[0]) for _, said in wrong)
    for kind, count in kinds.most_common(12):
        example = next(name for name, said in wrong if re.sub(r"'?\d+'?(\[%\w+\])?", 'N', said.splitlines()[0]) == kind)
        print(count, kind[:300], '| such as', example)
    print(len(list(MADE.glob('*.spv'))), 'checked,', len(wrong), 'wrong')
    print('all right' if is_right and not wrong else 'NOT RIGHT')
    sys.exit(0 if is_right and not wrong else 1)


if __name__ == '__main__':
    main()
