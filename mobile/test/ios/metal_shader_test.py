"""Checks JustMTL's shader translator (ios/justmtl): this Mac's Metal compiles what it makes of the shaders in a folder.

usage: python3 test/ios/metal_shader_test.py [folder or file ...]     (without one: build/shaders, those of the port itself)
A file is what the game wrote with SASRT_KEEPSHADERS=<file> (host/justvk/program.cpp): all the shaders that it used.
The texts are left in build_ios/metal_shaders.
"""
import array
import pathlib
import shutil
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]
OUT = PORT / 'build_ios'
TEXTS = OUT / 'metal_shaders'
PROGRAM = OUT / 'metal_shader_test'
SOURCES = [PORT / 'test/ios/metal_shader_test.mm', PORT / 'ios/justmtl/metal_shader.cpp',
           *(PORT / 'host/justvk/shader').glob('*.cpp')]


def unpacked(path):
    """The folder with each of a file's shaders, of which it can have the same one many times."""
    if path.is_dir():
        return path
    words = array.array('I', path.read_bytes())
    folder = OUT / f'{path.stem}_folder'
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    at, seen = 0, {}
    while at < len(words):
        shader = words[at + 1:at + 1 + words[at]].tobytes()
        seen.setdefault(shader, len(seen))
        at += 1 + words[at]
    for shader, number in seen.items():
        (folder / f'{number:04}.sm3_dxbc').write_bytes(shader)
    return folder


def main():
    OUT.mkdir(exist_ok=True)
    build = ['xcrun', '--sdk', 'macosx', 'clang++', '-std=c++17', '-O1', '-Wall', '-fobjc-arc',
             '-I', PORT / 'host', '-I', PORT / 'ios', '-I', PORT / 'host/justvk',
             '-isystem', PORT / 'third_party/dxvk/include/spirv/include', *SOURCES,
             '-framework', 'Metal', '-framework', 'Foundation', '-framework', 'CoreGraphics', '-o', PROGRAM]
    if subprocess.run([str(part) for part in build]).returncode:
        sys.exit('the test was not built')
    shutil.rmtree(TEXTS, ignore_errors=True)
    TEXTS.mkdir()
    folders = [unpacked(pathlib.Path(name)) for name in sys.argv[1:]] or [PORT / 'build/shaders']
    results = [subprocess.run([str(PROGRAM), str(folder), str(TEXTS)]).returncode for folder in folders]
    print('all right' if not any(results) else 'NOT RIGHT')
    sys.exit(any(results))


if __name__ == '__main__':
    main()
