"""What the build scripts share: where everything is, and how the compilers are started.

SASRT_PLATFORM in the environment says what is built for: android (without it), ios, or ios-simulator. The last two need
a Mac with Xcode, and have a folder of their own in build_ios.
"""
import os
import pathlib
import re
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
RE_TRANSFORMED = PORT.parent / 'Re-Transformed'
# What is only for one system is in a folder of its own; everything is found by its name alone.
sys.path += [str(PORT / folder / system) for folder in ('scripts', 'dev', 'test') for system in ('', 'android', 'ios')]
PLATFORM = os.environ.get('SASRT_PLATFORM', 'android')
IS_IOS = PLATFORM in ('ios', 'ios-simulator')
IS_SIMULATOR = PLATFORM == 'ios-simulator'
BUILD = PORT / 'build_ios' / PLATFORM if IS_IOS else PORT / 'build'

SDK = pathlib.Path(os.environ.get('LOCALAPPDATA', '')) / 'Android/Sdk'
NDK = SDK / 'ndk/29.0.14206865'
TOOLCHAIN = NDK / 'toolchains/llvm/prebuilt/windows-x86_64'
CLANG = TOOLCHAIN / 'bin/clang.exe'
CLANGXX = TOOLCHAIN / 'bin/clang++.exe'
ADB = SDK / 'platform-tools/adb.exe'

ANDROID_TARGET = '--target=aarch64-linux-android28'
IOS_VERSION = '15.0'  # the oldest that MoltenVK runs on
WORKERS = max(1, (os.cpu_count() or 4) - 2)  # the computer stays usable while it builds


def run(*command, **options):
    """Runs a program and returns its result; whether it went well is for the caller to look at."""
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, errors='replace',
                          stdin=subprocess.DEVNULL, **options)


def xcode(*arguments):
    """What Xcode's xcrun answers, such as the place of a tool."""
    return subprocess.run(['xcrun', *arguments], capture_output=True, text=True, check=True).stdout.strip()


if IS_IOS:
    CLANG, CLANGXX = xcode('-f', 'clang'), xcode('-f', 'clang++')
    os.environ['SDKROOT'] = xcode('--sdk', 'iphonesimulator' if IS_SIMULATOR else 'iphoneos', '--show-sdk-path')
    TARGET = f'--target=x86_64-apple-ios{IOS_VERSION}-simulator' if IS_SIMULATOR else f'--target=arm64-apple-ios{IOS_VERSION}'
else:
    TARGET = ANDROID_TARGET


def include(*folders, option='-I'):
    """The compiler's options for these folders: -I a -I b ..."""
    return [part for folder in folders for part in (option, str(folder))]


def is_up_to_date(target):
    """Whether the object is newer than everything it was made from, headers too (the compiler listed them in a .d file)."""
    listing = target.with_suffix('.d')
    if not target.exists() or not listing.exists():
        return False
    names = listing.read_text().split(': ', 1)[1].replace('\\\n', ' ')
    made = target.stat().st_mtime
    for name in re.findall(r'(?:\\ |[^\s\\]|\\(?=[^\s]))+', names):
        path = pathlib.Path(name.replace('\\ ', ' '))
        if not path.exists() or path.stat().st_mtime > made:
            return False
    return True


def write_if_changed(path, text):
    """Leaves the file alone when it already says this, so that what depends on it isn't built again."""
    if path.exists() and path.read_text() == text:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    write_text(path, text)
    return True


def write_text(path, text):
    """With the ends of lines as they are, on every computer."""
    with open(path, 'w', encoding='utf-8', newline='\n') as file:
        file.write(text)
