"""What the build scripts share: where everything is, and how the compilers are started."""
import os
import pathlib
import subprocess

PORT = pathlib.Path(__file__).resolve().parent.parent
RE_TRANSFORMED = PORT.parent / 'Re-Transformed'
BUILD = PORT / 'build'

SDK = pathlib.Path(os.environ.get('LOCALAPPDATA', '')) / 'Android/Sdk'
NDK = SDK / 'ndk/29.0.14206865'
TOOLCHAIN = NDK / 'toolchains/llvm/prebuilt/windows-x86_64'
CLANG = TOOLCHAIN / 'bin/clang.exe'
CLANGXX = TOOLCHAIN / 'bin/clang++.exe'
ADB = SDK / 'platform-tools/adb.exe'

ANDROID_TARGET = '--target=aarch64-linux-android28'
WORKERS = max(1, (os.cpu_count() or 4) - 2)  # the computer stays usable while it builds


def run(*command, **options):
    """Runs a program and returns its result; whether it went well is for the caller to look at."""
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, errors='replace',
                          stdin=subprocess.DEVNULL, **options)


def include(*folders, option='-I'):
    """The compiler's options for these folders: -I a -I b ..."""
    return [part for folder in folders for part in (option, str(folder))]


def write_if_changed(path, text):
    """Leaves the file alone when it already says this, so that what depends on it isn't built again."""
    if path.exists() and path.read_text() == text:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, newline='\n')
    return True
