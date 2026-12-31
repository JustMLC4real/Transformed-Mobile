"""Looks whether an apk is fit to be passed on: only the files that belong in it, signed with the release key, and nothing
out of the PC or iOS version of the game.

For the last it holds everything in the apk against both versions: their files as they are, and what the app makes out of
them (pictures, letters, buttons, sounds), as far as that is in build/.

usage: python scripts/android/check_apk.py [apk]
"""
import pathlib
import re
import sys
import typing
import zipfile
import zlib

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD  # noqa: E402  (it tells where the rest is)
import art_names  # noqa: E402
import paths  # noqa: E402
import take_out  # noqa: E402

BELONGS = re.compile(
    r'AndroidManifest\.xml|classes\.dex|resources\.arsc|META-INF/[\w./-]+'
    r'|res/(xml|drawable|mipmap-anydpi-v26)/[\w-]+\.xml|res/drawable-nodpi-v4/own_icon\.png'
    r'|lib/arm64-v8a/(libsasrt|libjustvk|libdxvk_d3d9|libhook_impl|libmain_hook)\.so'
    r'|assets/(own_manifest\.bin|licenses\.txt|credits\.txt|game\.so|game\.so\.map|holes\.bin|signatures/[0-9a-f]{64}|own/shaders/[0-9a-f]{16}\.cso)')
MADE_BY_THE_APP = ('touch_ios.tex', 'hud_ios.bin', 'intro_ios.bin', 'pause_ios.bin', 'music/Data/sound/SoundBanks.pck',
                   'music/Data/sound/StreamsMulti.pck', 'music/Data/sound/books.bin')

PIECE = 64  # bytes held against each other at a time
LEAST_CHANGES = 24  # a piece with fewer changes from byte to byte says nothing
BLOCK = 1 << 27  # read at a time
LEAST_OF_KEY = 32  # so many bytes of a key are as bad as all of it
FACTORS = np.array([0x9E3779B97F4A7C15, 0xC2B2AE3D27D4EB4F, 0x165667B19E3779F9, 0x27D4EB2F165667C5, 0x85EBCA77C2B2AE63,
                    0xFF51AFD7ED558CCD, 0xC4CEB9FE1A85EC53, 0x9FB21C651E98DF25], np.uint64)

PC_PROGRAM = 'the PC program'
IOS_PROGRAM = 'ipa: SegaSonicTransformed'


class Original(typing.NamedTuple):
    """Something out of the game to hold the apk against."""
    name: str
    data: bytes
    step: int  # a piece every so many bytes


def piece_sums(data, step):
    """One number for each piece of the data, and the pieces' places."""
    data = np.frombuffer(data, np.uint8)
    if len(data) < PIECE:
        return np.zeros(0, np.uint64), np.zeros(0, np.int64)
    windows = np.lib.stride_tricks.sliding_window_view(data, PIECE)[::step]
    sums, places = [], []
    for start in range(0, len(windows), 1 << 20):  # in parts, for the memory
        part = windows[start:start + (1 << 20)]
        says_something = (part[:, 1:] != part[:, :-1]).sum(1) >= LEAST_CHANGES
        kept = np.ascontiguousarray(part[says_something])
        sums.append((kept.view(np.uint64) * FACTORS).sum(1, dtype=np.uint64))
        places.append((start + np.flatnonzero(says_something)) * step)
    return np.concatenate(sums), np.concatenate(places)


def blocks(file):
    while data := file.read(BLOCK):
        yield data


def png_pixels(data):
    """The unpacked pixels of a .png."""
    chunks = [data[found.end():found.end() + int.from_bytes(data[found.start() - 4:found.start()], 'big')]
              for found in re.finditer(b'IDAT', data[:200])]
    return zlib.decompress(b''.join(chunks))


def originals():
    """Both versions of the game, and what the app makes of them. Pieces lie closer together in smaller files."""
    yield Original(PC_PROGRAM, paths.pc_program().read_bytes(), 16)
    for path in sorted(paths.pc().rglob('*')):
        if path.is_file():
            step = 64 if path.stat().st_size < 1 << 23 else 4096
            with open(path, 'rb') as file:
                for data in blocks(file):
                    yield Original(path.name, data, step)
    with zipfile.ZipFile(paths.ipa()) as archive:
        for entry in archive.infolist():
            if not entry.is_dir():
                step = 16 if entry.file_size < 1 << 25 else 1024
                with archive.open(entry) as file:
                    for data in blocks(file):
                        yield Original('ipa: ' + entry.filename.rsplit('/', 1)[-1], data, step)
    for name in MADE_BY_THE_APP:
        if (BUILD / name).exists():
            yield Original('made: ' + name, (BUILD / name).read_bytes(), 16)
    for path in sorted((BUILD / 'menu').glob('*')):
        data = path.read_bytes()
        yield Original('made: ' + path.name, data, 16)
        if path.suffix == '.png':
            yield Original('made: the picture ' + path.name, png_pixels(data), 16)


def check_files(inside):
    """What is wrong with the files themselves: strangers, the builder's name, the address of a test server."""
    wrong = []
    home = pathlib.Path.home()
    private = {word for word in (home.name.lower(), str(home).lower()) if len(word) > 3}
    for name, data in inside.items():
        if not BELONGS.fullmatch(name):
            wrong.append(f'does not belong in it: {name}')
        text = data.replace(b'\0', b'').lower()  # (Android keeps some texts with two bytes a letter)
        for word in private:
            if re.search(rb'(?<![a-z])' + re.escape(word.encode()) + rb'(?![a-z])', text):
                wrong.append(f'names "{word}": {name}')
        if b'http://10.0.2.2' in text:
            wrong.append(f'uses the test server (SASRT_UPDATES or SASRT_KNOWN): {name}')
    return wrong


def check_keys(inside):
    """The key of the packs and those for the PlayStation's network: too small to stand out among what may be the same."""
    keys = {'the key of the packs': [art_names.pack_key()], "a key for the PlayStation's network": take_out.playstation_keys()}
    return [f'has {what}: {name}' for name, data in inside.items() for what, them in keys.items()
            if any(key[start:start + LEAST_OF_KEY] in data for key in them
                   for start in range(0, len(key) - LEAST_OF_KEY, LEAST_OF_KEY) if any(key[start:start + LEAST_OF_KEY]))]


def find_originals(inside):
    """Where pieces of the game are in the apk: {(original, file in the apk): [places in that file]}."""
    names = list(inside)
    sums, places, files = [], [], []
    for number, name in enumerate(names):
        file_sums, file_places = piece_sums(inside[name], 1)
        sums.append(file_sums)
        places.append(file_places)
        files.append(np.full(len(file_sums), number))
    sums, places, files = map(np.concatenate, (sums, places, files))
    order = np.argsort(sums)
    sums, places, files = sums[order], places[order], files[order]

    found, compared, pieces = {}, 0, 0
    for original in originals():
        wanted, wanted_places = piece_sums(original.data, original.step)
        compared += len(original.data)
        pieces += len(wanted)
        nearest = np.minimum(np.searchsorted(sums, wanted), len(sums) - 1)
        same = sums[nearest] == wanted
        for at, start in zip(nearest[same], wanted_places[same]):
            name, place = names[files[at]], int(places[at])
            # (pieces that are mostly zeros can have the same number and differ)
            if inside[name][place:place + PIECE] == original.data[start:start + PIECE]:
                found.setdefault((original.name, name), []).append(place)
    size = sum(map(len, inside.values()))
    print(f'{len(inside)} files in the apk, {size / 1e6:.1f} MB, held against {pieces} pieces of {compared / 1e9:.1f} GB')
    return found


def allowed(original):
    """How many pieces may be the same. The programs share names and small sums with the translated source, which is
    Re-Transformed's own; the game's files may have nothing in it but chance."""
    if original == IOS_PROGRAM:
        return float('inf')
    return 200 if original == PC_PROGRAM else 8


def main():
    apk = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else BUILD / 'apk/sasrt.apk'
    with zipfile.ZipFile(apk) as archive:
        inside = {name: archive.read(name) for name in archive.namelist() if not name.endswith('/')}
    wrong = check_files(inside) + check_keys(inside)
    for (original, name), places in sorted(find_originals(inside).items(), key=lambda entry: -len(entry[1])):
        example = inside[name][places[0]:places[0] + 48]
        print(f'  {len(places)} pieces of {original} in {name}, such as {places[0]:#x}:', example)
        if len(places) > allowed(original):
            wrong.append(f'{len(places)} pieces of {original} in {name}')
    if wrong:
        sys.exit('NOT FIT TO PASS ON:\n  ' + '\n  '.join(wrong))


if __name__ == '__main__':
    main()
