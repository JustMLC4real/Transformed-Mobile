"""Builds the service for playing over the internet (server/main.cpp, host/online): a program for a Linux server that needs
nothing else there. It has to be built again with every change in host/online that the apps get too.

Made: build/online/sasrt-online, and with "test" also one for this computer, sasrt-online.exe, the test, online_test.exe, and
online_load.exe, which looks how many races a server can take.

Needs Zig, which has a compiler for every system in it (winget install zig.zig). On a Mac "test" does with Xcode's, and then only
makes those for this computer.

usage: python scripts/build_server.py [test]
"""
import concurrent.futures
import shutil
import sys

from common import BUILD, PORT, run

OUT = BUILD / 'online'
SHARED = [PORT / 'host/online' / f'{name}.cpp' for name in ('service', 'mail', 'socket')]
FLAGS = ['-std=c++17', '-O2', '-Wall', '-Wextra', '-Wno-missing-field-initializers']
IS_MAC = sys.platform == 'darwin'
LINUX = ['zig', 'c++', '-target', 'x86_64-linux-musl', '-static', '-s']
HERE = ['xcrun', '--sdk', 'macosx', 'clang++'] if IS_MAC else ['zig', 'c++', '-target', 'x86_64-windows-gnu']


def build(compiler, name, *sources):
    libraries = ['-lws2_32'] if compiler == HERE and not IS_MAC else []
    result = run(*compiler, *FLAGS, *sources, *SHARED, *libraries, '-o', OUT / name)
    return name, result.returncode, result.stderr


def main():
    is_test, has_zig = 'test' in sys.argv, shutil.which('zig')
    if not has_zig and not (IS_MAC and is_test):
        sys.exit('STOPPED: this needs Zig (winget install zig.zig)')
    OUT.mkdir(parents=True, exist_ok=True)
    server = PORT / 'server/main.cpp'
    jobs = [(LINUX, 'sasrt-online', server)] if has_zig else []
    if is_test:
        jobs += [(HERE, 'sasrt-online.exe', server),
                 (HERE, 'online_test.exe', PORT / 'test/online/online_test.cpp', PORT / 'host/online/client.cpp'),
                 (HERE, 'online_load.exe', PORT / 'test/online/online_load.cpp', PORT / 'host/online/client.cpp')]
    with concurrent.futures.ThreadPoolExecutor() as pool:
        results = [*pool.map(lambda job: build(*job), jobs)]
    for name, code, messages in results:
        print(messages or f'{name} built')
    if any(code for _, code, _ in results):
        sys.exit(1)


if __name__ == '__main__':
    main()
