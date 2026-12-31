"""Draws the iOS app's own icon, a finish flag that flies by: the Android app's (android/res/drawable/icon_front.xml and
icon_back.xml), of which Android shows the middle two thirds. Used by build_app_ios.py.
"""
import pathlib
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, PORT, write_text  # noqa: E402  (it tells where the rest is)

DRAWABLES = PORT / 'android/res/drawable'
ANDROID = '{http://schemas.android.com/apk/res/android}'
# As Info.plist names them, and how many pixels.
ICONS = {'AppIcon60x60@2x.png': 120, 'AppIcon60x60@3x.png': 180, 'AppIcon76x76@2x~ipad.png': 152,
         'AppIcon83.5x83.5@2x~ipad.png': 167}
TAKES = {'M': 2, 'L': 2, 'C': 6, 'l': 2, 'h': 1, 'z': 0, 'Z': 0}


def steps_of(path):
    """The path's steps, all told from the picture's corner: move, line, curve or close, with their points."""
    steps, x, y = [], 0, 0
    tokens = re.findall(r'[A-Za-z]|-?[\d.]+', path)
    sign = ''
    while tokens:
        if tokens[0].isalpha():
            sign = tokens.pop(0)
        numbers = [float(tokens.pop(0)) for _ in range(TAKES[sign])]
        if sign in 'zZ':
            steps.append('z')
            continue
        if sign == 'l':
            numbers = [x + numbers[0], y + numbers[1]]
        elif sign == 'h':
            numbers = [x + numbers[0], y]
        x, y = numbers[-2:]
        steps.append(' '.join(['m' if sign == 'M' else 'c' if sign == 'C' else 'l', *map(str, numbers)]))
    return steps


def drawing():
    gradient = ET.parse(DRAWABLES / 'icon_back.xml').getroot().find('gradient')
    lines = [f'back {gradient.get(ANDROID + side)[1:]}' for side in ('startColor', 'endColor')]
    for path in ET.parse(DRAWABLES / 'icon_front.xml').getroot().iter('path'):
        lines += [*steps_of(path.get(ANDROID + 'pathData')), f'fill {path.get(ANDROID + "fillColor")[1:]}']
    return '\n'.join(lines) + '\n'


def draw(folder):
    program, steps = BUILD / 'app_icon', BUILD / 'app_icon.txt'
    write_text(steps, drawing())
    subprocess.run(['xcrun', '--sdk', 'macosx', 'clang++', '-std=c++17', PORT / 'scripts/ios/app_icon.cpp', '-framework', 'CoreGraphics',
                    '-framework', 'ImageIO', '-framework', 'CoreFoundation', '-o', program], check=True)
    for name, size in ICONS.items():
        subprocess.run([program, steps, folder / name, str(size)], check=True)
