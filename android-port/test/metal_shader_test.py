"""Checks JustMTL's shader translator (host/justmtl): this Mac's Metal compiles what it makes of the shaders in a folder.

usage: python3 test/metal_shader_test.py [folder ...]     (without one: build/shaders, those of the port itself)
The texts are left in build_ios/metal_shaders.
"""
import pathlib
import shutil
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
OUT = PORT / 'build_ios'
TEXTS = OUT / 'metal_shaders'
PROGRAM = OUT / 'metal_shader_test'
SOURCES = [PORT / 'test/metal_shader_test.mm', PORT / 'host/justmtl/metal_shader.cpp',
           *(PORT / 'host/justvk/shader').glob('*.cpp')]


def main():
    OUT.mkdir(exist_ok=True)
    build = ['xcrun', '--sdk', 'macosx', 'clang++', '-std=c++17', '-O1', '-Wall', '-fobjc-arc', '-I', PORT / 'host',
             '-I', PORT / 'host/justvk', '-isystem', PORT / 'third_party/dxvk/include/spirv/include', *SOURCES,
             '-framework', 'Metal', '-framework', 'Foundation', '-framework', 'CoreGraphics', '-o', PROGRAM]
    if subprocess.run([str(part) for part in build]).returncode:
        sys.exit('the test was not built')
    shutil.rmtree(TEXTS, ignore_errors=True)
    TEXTS.mkdir()
    folders = sys.argv[1:] or [PORT / 'build/shaders']
    results = [subprocess.run([str(PROGRAM), str(folder), str(TEXTS)]).returncode for folder in folders]
    print('all right' if not any(results) else 'NOT RIGHT')
    sys.exit(any(results))


if __name__ == '__main__':
    main()
