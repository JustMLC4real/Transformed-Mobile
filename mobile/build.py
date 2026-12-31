"""Builds the whole port: build/apk/sasrt.apk.

The builder's own iOS version (.ipa) and PC version of the game are required: to leave out of the app what is the same in
the PC version's program (scripts/android/take_out.py), and to make sure that nothing of either is in it (scripts/android/check_apk.py).

usage: python build.py --ipa <file.ipa> --pc <the PC version's folder>     (the first time; later: python build.py)
       python build.py check       only looks whether everything needed is there
       python build.py install     also puts it on the connected device
"""
import argparse
import importlib.util
import os
import pathlib
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / 'scripts'))
import paths  # noqa: E402  (in scripts/)
from common import BUILD, NDK, PORT, RE_TRANSFORMED, SDK  # noqa: E402

PATCHES = PORT / 'patches'
DXVK = PORT / 'third_party/dxvk'
AS_IT_IS = ('git', '-c', 'core.autocrlf=false', '-c', 'core.safecrlf=false', '-c', 'user.name=builder', '-c', 'user.email=builder')
RE_TRANSFORMED_URL = 'https://github.com/Tyaap/Re-Transformed.git'


def check_programs():
    needed = {
        "Windows (the shaders are compiled with its own library)": os.name == 'nt',
        "Python's numpy (pip install numpy)": importlib.util.find_spec('numpy'),
        'git': shutil.which('git'),
        'a Java JDK, 17 or newer (javac)': shutil.which('javac'),
        f'the Android NDK {NDK.name} in {SDK}': NDK.exists(),
        'Android SDK build-tools': (SDK / 'build-tools').exists(),
        'an Android SDK platform': (SDK / 'platforms').exists(),
    }
    missing = [name for name, there in needed.items() if not there]
    if missing:
        sys.exit('STOPPED: these programs are needed too:\n  ' + '\n  '.join(missing))


def step(title, *command, folder=PORT, must_say=''):
    """Runs one step, which has to succeed, and returns what it printed."""
    started = time.time()
    result = subprocess.run([str(part) for part in command], cwd=folder, stdin=subprocess.DEVNULL, capture_output=True, text=True,
                            encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONIOENCODING': 'utf-8'})
    if result.returncode or must_say not in result.stdout:
        sys.exit(f'STOPPED at: {title}\n{(result.stdout + result.stderr)[-4000:]}')
    print(f'{title}: ok, {time.time() - started:.0f} s', flush=True)
    return result.stdout


def script(title, name, *arguments, must_say=''):
    return step(title, sys.executable, PORT / 'scripts' / name, *arguments, must_say=must_say)


def fetch_re_transformed():
    commit = (PATCHES / 're-transformed.commit').read_text().strip()
    source = os.environ.get('SASRT_RETRANSFORMED', RE_TRANSFORMED_URL)
    step('Re-Transformed fetched', 'git', 'clone', '-q', '-c', 'core.autocrlf=false', source, RE_TRANSFORMED)
    step('Re-Transformed at the right version', 'git', 'checkout', '-q', commit, folder=RE_TRANSFORMED)
    step('Re-Transformed changed for Android', 'git', 'apply', '--whitespace=nowarn', PATCHES / 're-transformed.patch',
         folder=RE_TRANSFORMED)


def fetch_dxvk():
    script('DXVK fetched', 'fetch_dxvk.py')
    # a history of its own, so that scripts/dxvk_patch.py can tell what the port changes
    step('DXVK prepared', 'git', 'init', '-q', folder=DXVK)
    step('DXVK put in it', *AS_IT_IS, 'add', '-A', '-f', folder=DXVK)
    step('DXVK kept as fetched', *AS_IT_IS, 'commit', '-q', '-m', 'DXVK 3.2.1 with its submodules, as fetched', folder=DXVK)
    step('DXVK changed for Android', *AS_IT_IS, 'apply', '--whitespace=nowarn', PATCHES / 'dxvk.patch',
         folder=DXVK)


def build():
    BUILD.mkdir(exist_ok=True)
    script('the game', 'build_guest.py', '-v', must_say=' 0 failed')
    script('the game linked', 'android/link_guest.py', must_say='0 errors')
    for old in (BUILD / 'shaders').glob('*'):  # only the present ones go in
        old.unlink()
    script('shaders listed', 'shader_variants.py')
    script('shaders made', 'make_shaders.py', 'local')
    script('renderer', 'android/build_justvk.py')
    script('the other renderer (DXVK)', 'android/build_dxvk.py', '-i')
    script('Android side', 'android/build_host.py')
    print(script('the app', 'android/build_apk.py').strip())
    print(script('nothing of the game in it', 'android/check_apk.py').splitlines()[0])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--ipa')
    parser.add_argument('--more-ipa', action='append', help='another iOS version, for its icon; may be given more than once')
    parser.add_argument('--pc')
    parser.add_argument('what', nargs='?', choices=['check', 'install'])
    arguments = parser.parse_args()

    paths.remember(arguments.ipa, arguments.pc, arguments.more_ipa)
    print(f'iOS version: {paths.ipa()}\nPC version:  {paths.pc()}', flush=True)
    check_programs()
    if arguments.what == 'check':
        print('everything needed is there')
        return
    if not RE_TRANSFORMED.exists():
        fetch_re_transformed()
    if not DXVK.exists():
        fetch_dxvk()
    build()
    if arguments.what == 'install':
        print(script('installed', 'android/build_apk.py', 'install').strip().splitlines()[-1])


if __name__ == '__main__':
    main()
