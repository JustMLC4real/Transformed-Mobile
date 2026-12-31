"""Checks what the app makes out of the player's own copies of the game (host/art): the start screen's pictures and letters,
the touch buttons, the race screen and the pause menu.

Builds host/art as a program, runs it on the emulator, and holds the sum of every file it makes against art_sums.txt.
What was made is put in build/ as well, for the runs without the app and for check_apk.py and check_words.py.
Unpacking Deflate64 is tested with a .zip that 7-Zip makes, when that is installed.

usage: python test/art_test.py [new]     (new: what is made now is as it should be; writes art_sums.txt)
"""
import hashlib
import os
import pathlib
import re
import shutil
import sys
import zipfile

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'scripts'))
from common import BUILD, CLANG, CLANGXX, run  # noqa: E402  (it tells where the rest is)
from check_apk import png_pixels  # noqa: E402
from device import GAME_FOLDER, adb, shell  # noqa: E402
from libraries import ART_FLAGS, jxrlib_sources  # noqa: E402
from packs import Pack  # noqa: E402

WORK = BUILD / 'art_test'
MADE = WORK / 'out'
SUMS = PORT / 'test/art_sums.txt'
ON_DEVICE = '/data/local/tmp/art'
TARGET = '--target=x86_64-linux-android30'  # the emulator's
SEVEN_ZIP = pathlib.Path(os.environ.get('ProgramFiles', 'C:/Program Files')) / '7-Zip/7z.exe'


def must(result):
    if result.returncode:
        sys.exit(result.stdout + result.stderr)
    if result.stderr:
        print(result.stderr)


def build():
    WORK.mkdir(parents=True, exist_ok=True)
    objects = []
    for source in jxrlib_sources():
        target = WORK / f'{source.stem}.o'
        if not target.exists():
            must(run(CLANG, TARGET, '-O2', '-w', '-fPIC', '-Wno-error=implicit-function-declaration', *ART_FLAGS,
                     '-I', PORT / 'host/libraries/jxr/image/decode', '-c', source, '-o', target))
        objects.append(target)
    must(run(CLANGXX, TARGET, '-std=c++17', '-O2', '-Wall', *ART_FLAGS, *(PORT / 'host/art').glob('*.cpp'),
             PORT / 'test/art_test.cpp', *objects, '-static-libstdc++', '-lz', '-o', WORK / 'art_test'))


def kept_ios_files():
    """The files that the app keeps of the iOS version, as Art.java names them."""
    folder = WORK / 'sip'
    source = (PORT / 'android/java/nl/sasrt/files/Art.java').read_text(encoding='utf-8')
    names = re.findall(r'"(\w+/\w+)"', source[source.index('IOS = {'):].split('}', 1)[0])
    missing = {name: folder / f'{name.split("/")[1]}.sip' for name in names}
    missing = {name: path for name, path in missing.items() if not path.exists()}
    if missing:
        pack = Pack('ios', 'common')
        folder.mkdir(parents=True, exist_ok=True)
        for name, path in missing.items():
            path.write_bytes(pack.get(f'ui/felores/{name}.sta.sip'))
    return folder


def make():
    shutil.rmtree(MADE, ignore_errors=True)
    shell(f'rm -rf {ON_DEVICE}/out; mkdir -p {ON_DEVICE}/out/menu')
    for path in (WORK / 'art_test', kept_ios_files()):
        adb('push', '--sync', path, f'{ON_DEVICE}/')
    print(shell(f'chmod 755 {ON_DEVICE}/art_test; '
                f'{ON_DEVICE}/art_test {GAME_FOLDER}/Data {ON_DEVICE}/sip {ON_DEVICE}/out 2>&1'))
    for kind, source in (('ios', f'{ON_DEVICE}/sip'), ('windows', f'{GAME_FOLDER}/Data')):
        print(shell(f'mkdir -p {ON_DEVICE}/out/buttons_{kind}; '
                    f'{ON_DEVICE}/art_test {kind}_buttons {source} {ON_DEVICE}/out/buttons_{kind} 2>&1'))
    adb('pull', f'{ON_DEVICE}/out', WORK)


def sum_of(path):
    """Pictures by their pixels: how those are packed is up to the device's zlib."""
    data = path.read_bytes()
    if path.suffix == '.png':
        data = data[16:26] + png_pixels(data)  # its size and kind, and the pixels
    return hashlib.sha256(data).hexdigest()


def compare(write_new):
    sums = {path.relative_to(MADE).as_posix(): sum_of(path) for path in sorted(MADE.rglob('*')) if path.is_file()}
    if write_new:
        SUMS.write_text(''.join(f'{value} {name}\n' for name, value in sums.items()), encoding='utf-8', newline='\n')
    wanted = {name: value for value, name in (line.split(' ', 1) for line in SUMS.read_text(encoding='utf-8').splitlines())}
    different = [name for name in sorted({*sums, *wanted}) if sums.get(name) != wanted.get(name)]
    print(len(sums), 'files made;', f'DIFFERENT: {different}' if different else 'all as they should be')
    return not different


def test_deflate64():
    if not SEVEN_ZIP.exists():
        print('7-Zip is not installed: Deflate64 not tested')
        return True
    original, packed, unpacked = MADE / 'touch_ios.tex', WORK / 'deflate64.zip', WORK / 'deflate64.out'
    packed.unlink(missing_ok=True)
    must(run(SEVEN_ZIP, 'a', '-tzip', '-mm=Deflate64', packed, original))
    with zipfile.ZipFile(packed) as archive:
        entry = archive.infolist()[0]
    with open(packed, 'rb') as file:
        file.seek(entry.header_offset + 26)  # the lengths of the name and of the extra data, which the head ends with
        lengths = file.read(4)
    start = entry.header_offset + 30 + int.from_bytes(lengths[:2], 'little') + int.from_bytes(lengths[2:], 'little')
    adb('push', packed, f'{ON_DEVICE}/')
    print(shell(f'{ON_DEVICE}/art_test deflate64 {start} {entry.compress_size} '
                f'< {ON_DEVICE}/deflate64.zip 2>&1 > {ON_DEVICE}/deflate64.out'))
    adb('pull', f'{ON_DEVICE}/deflate64.out', unpacked)
    is_same = entry.compress_type == 9 and unpacked.read_bytes() == original.read_bytes()
    print('Deflate64', 'ok' if is_same else 'WRONG')
    return is_same


def use():
    for path in MADE.glob('*_ios.*'):
        shutil.copy2(path, BUILD)
    shutil.copytree(MADE / 'menu', BUILD / 'menu', dirs_exist_ok=True)


def main():
    build()
    make()
    is_right = compare('new' in sys.argv[1:])
    is_right = test_deflate64() and is_right
    if is_right:
        use()
    sys.exit(0 if is_right else 1)


if __name__ == '__main__':
    main()
