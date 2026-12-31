"""Checks the movie decoder (host/movie) by itself: it decodes a movie on the emulator, and ffmpeg (on the PATH) decodes the
same one on the computer. Both should give the same pictures and sound, but for the rounding.

usage: python test/movie_test.py [movie] [pictures]     (without: 300 pictures of gameclear)
"""
import array
import math
import pathlib
import re
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'scripts'))
from common import BUILD, CLANGXX, run  # noqa: E402  (it tells where the rest is)
import paths  # noqa: E402
from device import GAME_FOLDER, adb, shell  # noqa: E402

WORK = BUILD / 'mov'
ON_DEVICE = '/data/local/tmp/movie_test'
TARGET = '--target=x86_64-linux-android30'  # the emulator's
SIZE, RATE = '1280x720', '30'  # of all the game's movies
LEAST_PSNR = 40  # dB; pictures that differ in the rounding alone are well above this
LEAST_SOUND_RATIO = 40  # dB between the sound and the difference; ffmpeg rounds the prediction's weights another way


def must(result):
    if result.returncode:
        sys.exit(result.stdout + result.stderr)
    return result.stdout


def build():
    WORK.mkdir(parents=True, exist_ok=True)
    decoders = [path for path in (PORT / 'host/movie').glob('*.cpp') if path.name != 'movie.cpp']  # (that one is the player)
    must(run(CLANGXX, TARGET, '-std=c++17', '-O2', '-Wall', '-static-libstdc++', *decoders, PORT / 'test/movie_test.cpp',
             '-o', WORK / 'movie_test'))


def decode(movie, count):
    """Returns the files with the pictures and the sound."""
    shell(f'mkdir -p {ON_DEVICE}')
    adb('push', WORK / 'movie_test', f'{ON_DEVICE}/')
    print(shell(f'cd {ON_DEVICE}; chmod 755 movie_test; '
                f'./movie_test {GAME_FOLDER}/Data/movies/{movie}.usm pictures.yuv sound.raw {count}'))
    for name in ('pictures.yuv', 'sound.raw'):
        adb('pull', f'{ON_DEVICE}/{name}', WORK / name)
    shell(f'rm -r {ON_DEVICE}')
    return WORK / 'pictures.yuv', WORK / 'sound.raw'


def same_pictures(original, pictures, count):
    # numbered from 0 on in both, as the rates in the files don't matter here
    compare = f'[0:v]setpts=N,trim=end_frame={count}[theirs];[1:v]setpts=N[ours];[theirs][ours]psnr=stats_file=-[out]'
    stats = must(run('ffmpeg', '-v', 'error', '-i', original, '-f', 'rawvideo', '-pix_fmt', 'yuv420p', '-s', SIZE, '-r', RATE,
                     '-i', pictures, '-lavfi', compare, '-map', '[out]', '-f', 'null', '-'))
    values = [float(value) for value in re.findall(r'psnr_avg:(\S+)', stats)]  # inf: exactly the same
    if not values:
        print('no pictures')
        return False
    lowest = min(values)
    exact = values.count(float('inf'))
    print(f'{len(values)} pictures compared, {exact} exactly the same, lowest PSNR {lowest} at {values.index(lowest) + 1}')
    return lowest >= LEAST_PSNR


def samples_of(path):
    return array.array('h', path.read_bytes())


def same_sound(original, sound):
    reference = WORK / 'reference.raw'
    result = run('ffmpeg', '-v', 'error', '-y', '-i', original, '-map', '0:a', '-f', 's16le', reference)
    if result.returncode:
        print('sound: not compared, as ffmpeg does not know it (so it is with logos)')
        return True
    ours, theirs = samples_of(sound), samples_of(reference)
    difference = sum((a - b) ** 2 for a, b in zip(ours, theirs))
    ratio = 10 * math.log10(sum(b * b for b in theirs) / difference) if difference else math.inf
    print(f'sound: {len(ours)} samples and {len(theirs)}, {ratio:.1f} dB above the difference')
    return len(ours) == len(theirs) and ratio >= LEAST_SOUND_RATIO


def main():
    movie = sys.argv[1] if len(sys.argv) > 1 else 'gameclear'
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 300
    original = paths.pc() / f'movies/{movie}.usm'
    build()
    pictures, sound = decode(movie, count)
    results = [same_pictures(original, pictures, count), same_sound(original, sound)]
    pictures.unlink()  # hundreds of megabytes
    print('all right' if all(results) else 'WRONG')
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
