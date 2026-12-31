"""Takes out of build/game.so every stretch that is, byte for byte, also in the PC version's program (its ready-made
shaders, tables and texts, which Re-Transformed's source repeats). The app puts them back out of the player's own program
(android/java/nl/sasrt/game/Image.java). The keys for the PlayStation's network go for good: they aren't in that program, and
nothing here uses them.

Made: build/share_image/game.so, the image with those stretches empty, and holes.bin:
  how many there are (int32)
  the sha256 of the stretches, one after the other, and that of the whole image
  for each: its place in the image, its place in the program and its length (int32 each)

usage: python scripts/android/take_out.py
"""
import hashlib
import re
import struct
import typing

import numpy as np
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, RE_TRANSFORMED  # noqa: E402  (it tells where the rest is)
import paths  # noqa: E402

OUT = BUILD / 'share_image'
PLAYSTATION_KEYS = RE_TRANSFORMED / 'recon/Libraries/Race/Source/GameManager.cpp'
WINDOW = 32  # the least that is looked for
LEAST = 40  # shorter ones stay: those are chance
LEAST_CHANGES = 8  # a window with fewer changes from byte to byte (such as all zeroes) says nothing


class Hole(typing.NamedTuple):
    in_image: int
    in_program: int
    length: int


def window_sums(data):
    """One number for each window of 32 bytes, at every place."""
    factors = np.random.default_rng(1).integers(1, 1 << 63, WINDOW // 8, dtype=np.uint64) * 2 + 1
    windows = np.lib.stride_tricks.sliding_window_view(data, WINDOW)
    return (np.ascontiguousarray(windows).view(np.uint64) * factors).sum(1, dtype=np.uint64)


def candidates(image, program):
    """Places in the image whose window is also in the program: pairs of (in the image, in the program)."""
    program_sums = window_sums(program)
    order = np.argsort(program_sums, kind='stable')
    program_sums = program_sums[order]
    image_sums = window_sums(image)
    nearest = np.minimum(np.searchsorted(program_sums, image_sums), len(program_sums) - 1)
    places = np.flatnonzero(program_sums[nearest] == image_sums)

    windows = np.lib.stride_tricks.sliding_window_view(image, WINDOW)
    says_something = [(windows[part, 1:] != windows[part, :-1]).sum(1) >= LEAST_CHANGES
                      for part in np.array_split(places, max(1, len(places) >> 18))]  # in parts, for the memory
    places = places[np.concatenate(says_something)]
    return zip(places.tolist(), order[nearest[places]].tolist())


def same_length(image, program, at_image, at_program):
    """How many bytes are the same from these places on."""
    length = 0
    while True:
        block = min(4096, len(image) - at_image - length, len(program) - at_program - length)
        if block <= 0:
            return length
        differ = np.flatnonzero(image[at_image + length:at_image + length + block]
                                != program[at_program + length:at_program + length + block])
        if len(differ):
            return length + int(differ[0])
        length += block


def find_holes(image, program):
    holes, end = [], 0
    for at_image, at_program in candidates(image, program):
        if at_image < end or same_length(image, program, at_image, at_program) < WINDOW:
            continue
        while at_image > end and at_program and image[at_image - 1] == program[at_program - 1]:
            at_image -= 1
            at_program -= 1
        length = same_length(image, program, at_image, at_program)
        if length >= LEAST:
            holes.append(Hole(at_image, at_program, length))
            end = at_image + length
    return holes


def playstation_keys():
    """For each of the two editions its name on the network, the signature and the passphrase, as they lie in the image."""
    source = PLAYSTATION_KEYS.read_text(encoding='utf-8')
    source = source[source.index('SumoPlatformInitData init = {'):]
    names = [''.join(re.findall(r"'(\w)'", letters)) for letters in re.findall(r"\{ ('N', 'P', [^}]*), 0 \}", source)]
    numbers = [bytes(int(value, 16) for value in re.findall(r'0x(\w\w)\b', block)) for block in re.findall(r'\{([^{}]*)\}', source)]
    signatures, passphrases = ([block for block in numbers if len(block) == size] for size in (160, 128))
    keys = [name.encode().ljust(12, b'\0') + signature + passphrase
            for name, signature, passphrase in zip(names, signatures, passphrases)]
    assert len(keys) == 2
    return keys


def without_playstation_keys(image):
    for key in playstation_keys():
        assert image.count(key) == 1
        image = image.replace(key, bytes(len(key)))
    return image


def main():
    image = without_playstation_keys((BUILD / 'game.so').read_bytes())
    program = paths.pc_program().read_bytes()
    holes = find_holes(np.frombuffer(image, np.uint8), np.frombuffer(program, np.uint8))

    emptied = bytearray(image)
    for hole in holes:
        emptied[hole.in_image:hole.in_image + hole.length] = bytes(hole.length)
    restored = bytearray(emptied)
    for hole in holes:
        restored[hole.in_image:hole.in_image + hole.length] = program[hole.in_program:hole.in_program + hole.length]
    assert bytes(restored) == image

    stretches = b''.join(program[hole.in_program:hole.in_program + hole.length] for hole in holes)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'game.so').write_bytes(emptied)
    (OUT / 'holes.bin').write_bytes(struct.pack('<i', len(holes)) + hashlib.sha256(stretches).digest()
                                    + hashlib.sha256(image).digest() + b''.join(struct.pack('<3i', *hole) for hole in holes))
    print(f'taken out of the image: {len(stretches)} bytes in {len(holes)} stretches')


if __name__ == '__main__':
    main()
