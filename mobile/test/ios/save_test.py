"""Checks on a Mac what the iOS app does with the player's progress: replacing it, deleting it, and getting it back.

usage: python3 test/ios/save_test.py
"""
import pathlib
import subprocess
import sys
import tempfile

PORT = pathlib.Path(__file__).resolve().parents[2]
NATIVE = PORT / 'ios/native'


def main():
    with tempfile.TemporaryDirectory() as folder:
        program = pathlib.Path(folder) / 'save_test'
        subprocess.run(['xcrun', '--sdk', 'macosx', 'clang++', '-std=c++17', '-Wall', '-Wextra', '-I', NATIVE,
                        PORT / 'test/ios/save_test.cpp', NATIVE / 'launcher/save_file.cpp', '-o', program], check=True)
        sys.exit(subprocess.run([program, pathlib.Path(folder) / 'app']).returncode)


if __name__ == '__main__':
    main()
