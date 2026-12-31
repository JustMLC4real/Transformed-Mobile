"""Shows the start screen of the iOS app without a device: draws its pages to pictures, on a Mac.

usage: python3 dev/ios/menu_pictures.py <folder with the menu's pictures> [language] [width x height in points] [taken at the sides]
The folder is what MakeStartScreen (host/art) made: the program of test/art_test.cpp does that out of the PC version.
Made: a picture of each page in build_ios/menu. (That with the touch buttons needs their pictures beside that folder, in
buttons_ios: MakeIosButtonPictures.)
"""
import os
import pathlib
import shutil
import subprocess
import sys

os.environ['SASRT_PLATFORM'] = 'ios'
PORT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PORT / 'scripts'))
from common import BUILD  # noqa: E402  (it tells where the rest is)
import menu_words  # noqa: E402

OUT = PORT / 'build_ios/menu'
PROGRAM = PORT / 'build_ios/menu_pictures'


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    folder, language, size, taken, *_ = [*sys.argv[1:], *['', 'nl', '736x414', '0'][len(sys.argv) - 1:]]
    menu_words.main()
    build = ['xcrun', '--sdk', 'macosx', 'clang++', '-std=c++17', '-O2', '-Wall', '-Wextra',
             '-I', PORT / 'host', '-I', PORT / 'ios/native', '-I', BUILD / 'gen',
             PORT / 'dev/ios/menu_pictures.cpp', *(PORT / 'ios/native/menu').glob('*.cpp'),
             '-framework', 'CoreGraphics', '-framework', 'CoreText', '-framework', 'ImageIO',
             '-framework', 'CoreFoundation', '-o', PROGRAM]
    if subprocess.run([str(part) for part in build]).returncode:
        sys.exit('not built')
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    drawn = subprocess.run([str(PROGRAM), folder, f'{OUT}/', *size.split('x'), language, taken, str(PORT / 'android/assets/credits.txt')])
    sys.exit(drawn.returncode)


if __name__ == '__main__':
    main()
