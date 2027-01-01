"""Builds and runs online_test.cpp: the service and the phone's side of racing together, on this computer.

usage: python test/online/online_test.py
"""
import pathlib
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]


def main():
    subprocess.run([sys.executable, PORT / 'scripts/build_server.py', 'test'], check=True)
    sys.exit(subprocess.run([PORT / 'build/online/online_test.exe'], timeout=150).returncode)


if __name__ == '__main__':
    main()
