"""Checks the other ways to cut holes (host/dxvk/vk_holes.cpp) on the game's own programs: each has to be a program that
Vulkan takes, by Khronos' spirv-val. The device only runs the changing, no graphics.

usage: python test/holes_test.py <folder with programs, fs.*.spv, from DXVK_SHADER_DUMP_PATH> [how many]
"""
import concurrent.futures
import pathlib
import struct
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / 'scripts'))
sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / 'dev'))
from common import BUILD, CLANGXX, PORT, run  # noqa: E402
from device import adb, shell  # noqa: E402

WAYS = ('ends at holes', 'writes depth', 'both')
FOLDER = '/data/local/tmp/holes'


def split(data):
    at = 0
    while at < len(data):
        size = struct.unpack_from('<I', data, at)[0] * 4
        yield data[at + 4:at + 4 + size]
        at += 4 + size


def main():
    programs = {path.name: path for path in pathlib.Path(sys.argv[1]).rglob('fs.*.spv')}
    most = int(sys.argv[2]) if len(sys.argv) > 2 else len(programs)
    names = sorted(programs)[:most]
    out = BUILD / 'holes'
    out.mkdir(exist_ok=True)
    given = [programs[name].read_bytes() for name in names]
    (out / 'in.bin').write_bytes(b''.join(struct.pack('<I', len(code) // 4) + code for code in given))
    target = 'x86_64' if 'x86_64' in shell('uname -m') else 'aarch64'
    vulkan = PORT / 'third_party/dxvk/include'
    built = run(CLANGXX, f'--target={target}-linux-android30', '-std=c++20', '-O2', '-static-libstdc++',
                f'-I{vulkan / "vulkan/include"}', f'-I{vulkan / "spirv/include"}', PORT / 'test/holes_test.cpp', '-o', out / 'holes_test')
    if built.returncode:
        sys.exit(built.stderr)
    shell(f'mkdir -p {FOLDER}')
    adb('push', out / 'holes_test', out / 'in.bin', f'{FOLDER}/')
    shell(f'cd {FOLDER} && chmod 755 holes_test && ./holes_test in.bin out.bin')
    adb('pull', f'{FOLDER}/out.bin', out / 'out.bin')
    shell(f'rm -r {FOLDER}')
    made = list(split((out / 'out.bin').read_bytes()))
    validator = next(pathlib.Path(CLANGXX).parents[5].glob('shader-tools/*/spirv-val*'))

    def check(number):
        code = made[number]
        if not code:
            return None
        path = out / f'{number}.spv'
        path.write_bytes(code)
        said = subprocess.run([str(validator), '--target-env', 'vulkan1.3', str(path)], capture_output=True, text=True)
        path.unlink()
        return f'{names[number // len(WAYS)]}, {WAYS[number % len(WAYS)]}: {said.stdout or said.stderr}' if said.returncode else ''

    with concurrent.futures.ThreadPoolExecutor() as workers:
        results = list(workers.map(check, range(len(made))))
    wrong = [result for result in results if result]
    print(f'{len(names)} programs, {sum(result is not None for result in results)} changed ones, {len(wrong)} wrong')
    print('\n'.join(wrong[:5]))
    sys.exit(1 if wrong or len(made) != len(names) * len(WAYS) else 0)


if __name__ == '__main__':
    main()
