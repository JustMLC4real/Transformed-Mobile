"""Checks what the iOS app does with mods, on a Mac: which files of a mod go where, what it makes of a maker's text, the list of
those on the device, and fetching and unpacking one. The mods are made here, and a small site of its own gives them.

usage: python3 test/ios/mods_test.py
"""
import concurrent.futures
import functools
import hashlib
import http.server
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import threading

os.environ['SASRT_PLATFORM'] = 'ios'
PORT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PORT / 'scripts'))
from common import WORKERS, run  # noqa: E402  (it tells where the rest is)
import files_test  # noqa: E402
import menu_words  # noqa: E402
from files_test import COMPILER, HOST, NATIVE, compile_source  # noqa: E402
from libraries import library_sources  # noqa: E402

OUT = PORT / 'build_ios/mods_test'
PROGRAM = OUT / 'mods_test'
SITE = OUT / 'site'
FILES = ('disk.mm', 'mod_places.cpp', 'mod_unpacker.cpp', 'stream.cpp', 'supplied_file.cpp', 'supply.cpp', 'zip_reader.cpp',
         'archive_reader.cpp')
# The files of each mod, and what they are packed with.
MODS = {
    'character.zip': ['My mod/readme.txt', 'My mod/Miku/Miku.cpu.spc', 'My mod/Miku/Miku.gpu.spc', 'My mod/Miku_fe/Miku_fe.cpu.spc'],
    'folders.7z': ['Data/GameData/Racers.zat', 'Data/ui/frontend/a/b.stz'],
    'versions.zip': ['Red/Data/ui/car.stz', 'Blue + White/Data/ui/car.stz', 'Data/ui/both.stz'],
    'windows.zip': ['ui/car.stz', 'Patch.EXE'],
    'nothing.zip': ['notes/readme.txt'],
    'more.zip': ['Data/Movies/Intro.usm', 'Data/Movies/notes.txt', 'Data/Sound/music/a.pck', 'Data/Sound/b.pck'],
    'save.zip': ['212480/remote/ast_save.bin'],
    'bad_save.zip': ['remote/ast_save.bin', 'ui/car.stz'],
    'look.zip': ['ReShade.ini', 'Warm Preset.ini', 'Cold Preset.ini', 'dxgi.dll'],
    'apart.zip': ['characters/avatar/avatar.cpu.spc', 'characters/mii/mii.cpu.spc'],
}


def saved_game():
    """One that the game takes: the sum of what follows, the kind of file, a sum of the data, and how many bytes of data."""
    size, used = 600064, 64
    numbers = [2, 0, used, *([7] * (used // 4))]
    return struct.pack(f'<{len(numbers) + 1}I', sum(numbers), *numbers).ljust(size, b'\0')


CONTENTS = {('save.zip', '212480/remote/ast_save.bin'): saved_game(),
            ('look.zip', 'ReShade.ini'): b'[GENERAL]\r\nPresetPath=.\\Presets\\Cold Preset.ini\r\nx=1\r\n'}


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    files_test.OUT.mkdir(parents=True, exist_ok=True)
    menu_words.main()
    sources = [*(NATIVE / 'files' / name for name in FILES), *(NATIVE / 'mods').glob('*.cpp'), *(NATIVE / 'mods').glob('*.mm'),
               *(NATIVE / 'menu' / name for name in ('canvas.cpp', 'words.cpp')), NATIVE / 'launcher/save_file.cpp',
               *(HOST / 'art' / name for name in ('bytes.cpp', 'deflate64.cpp')),
               PORT / 'test/ios/mods_test.mm', *library_sources()]
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        objects = list(pool.map(compile_source, sources))
    frameworks = [part for name in ('Foundation', 'CoreGraphics', 'CoreText', 'ImageIO') for part in ('-framework', name)]
    result = run(*COMPILER, *objects, *frameworks, '-lz', '-o', PROGRAM)
    if result.returncode:
        sys.exit(result.stderr[:3000])


def make_mods():
    """Gives the size and the sum of each."""
    shutil.rmtree(SITE, ignore_errors=True)
    SITE.mkdir()
    about = {}
    for name, files in MODS.items():
        folder = OUT / 'making' / name
        shutil.rmtree(folder, ignore_errors=True)
        for file in files:
            (folder / file).parent.mkdir(parents=True, exist_ok=True)
            (folder / file).write_bytes(CONTENTS.get((name, file), (file * 20000).encode()))
        kind = ['--format', '7zip'] if name.endswith('.7z') else ['--format', 'zip']
        subprocess.run(['bsdtar', *kind, '-cf', SITE / name, *sorted({file.split('/')[0] for file in files})], cwd=folder, check=True)
        data = (SITE / name).read_bytes()
        about[name] = (len(data), hashlib.md5(data).hexdigest())
    return about


class Site(http.server.SimpleHTTPRequestHandler):
    """Gives the mods. Under breaks/ the connection is gone each time that a third of the file went by, and it goes on from where it is
    asked to; under again/ that happens once, and it always starts at the beginning."""
    broken = set()

    def log_message(self, *_):
        pass

    def do_GET(self):
        way, _, name = self.path[1:].partition('/')
        if way not in ('breaks', 'again'):
            super().do_GET()
            return
        data = (SITE / name).read_bytes()
        asked = self.headers.get('Range')
        first = int(asked.removeprefix('bytes=').rstrip('-')) if asked and way == 'breaks' else 0
        most = len(data) // 3 + 1 if self.path not in self.broken or way == 'breaks' else len(data)
        self.broken.add(self.path)
        self.send_response(206 if first else 200)
        self.send_header('Content-Length', str(len(data) - first))
        self.end_headers()
        self.wfile.write(data[first:first + most])
        self.close_connection = True


def main():
    build()
    about = make_mods()
    site = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Site, directory=str(SITE)))
    threading.Thread(target=site.serve_forever, daemon=True).start()
    game = OUT / 'game'
    shutil.rmtree(game, ignore_errors=True)
    game.mkdir()
    words = [str(word) for name, (size, md5) in about.items() for word in (name, size, md5)]
    result = subprocess.run([str(PROGRAM), str(game), f'http://127.0.0.1:{site.server_port}/', *words], timeout=120)
    sys.exit(result.returncode)


if __name__ == '__main__':
    main()
