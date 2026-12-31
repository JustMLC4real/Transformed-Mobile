"""Checks how the iOS app takes the player's files, on a Mac: in a folder, and packed in every kind of file that it knows, also when
those lie in each other; and files that are no good. What it has at the end is held against the originals.

For the packed ones it makes a small game, in which only what the app looks into is real and the rest is empty: that takes a few
minutes the first time, and 1 GB in build_ios/files_test.

usage: python3 test/ios/files_test.py [which test ...]
"""
import concurrent.futures
import functools
import os
import pathlib
import shutil
import subprocess
import sys

PORT = pathlib.Path(__file__).resolve().parents[2]
os.environ['SASRT_PLATFORM'] = 'ios'
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, WORKERS, include, run  # noqa: E402  (it tells where the rest is)
import art_names  # noqa: E402
import menu_words  # noqa: E402
import paths  # noqa: E402
import take_out_ios  # noqa: E402
from libraries import ART_FLAGS, LIBARCHIVE, library_flags, library_sources  # noqa: E402

HOST, NATIVE = PORT / 'host', PORT / 'ios/native'
OUT = PORT / 'build_ios/files_test'
PROGRAM = OUT / 'files_test'
GAME, PACKED = OUT / 'game/SASRT', OUT / 'packed'
COMPILER = ['xcrun', '--sdk', 'macosx', 'clang++']
OWN_FLAGS = ['-std=c++17', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter',
             *include(HOST, NATIVE, BUILD / 'gen', LIBARCHIVE)]


def flags_of(source):
    if HOST / 'libraries' in source.parents:
        return ['-x', 'c', '-O2', '-w', *library_flags(source)]
    if source.parent.name == 'art':
        return [*OWN_FLAGS, *ART_FLAGS]
    return [*OWN_FLAGS, *(['-fobjc-arc'] if source.suffix == '.mm' else [])]


def compile_source(source):
    target = OUT / f'{source.parent.name}_{source.stem}.o'
    is_library = HOST / 'libraries' in source.parents
    if not (is_library and target.exists() and target.stat().st_mtime > source.stat().st_mtime):
        result = run(*COMPILER, *flags_of(source), '-c', source, '-o', target)
        if result.stderr:
            print(result.stderr[:3000])
        if result.returncode:
            sys.exit(f'{source.name} is not built')
    return target


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    menu_words.main()
    art_names.main()
    own = [source for source in (*(HOST / 'art').glob('*.cpp'), *(NATIVE / 'files').glob('*.*')) if source.suffix in ('.cpp', '.mm')]
    sources = [source for source in own if source.stem != 'jni'] + [
        NATIVE / 'player_program.mm', NATIVE / 'menu/words.cpp', PORT / 'test/ios/files_test.cpp', *library_sources()]
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        objects = list(pool.map(compile_source, sources))
    result = run(*COMPILER, *objects, '-framework', 'Foundation', '-lz', '-o', PROGRAM)
    if result.returncode:
        sys.exit(result.stderr[:3000])
    shutil.copy2(take_out_ios.OUT / 'holes.bin', OUT)


def make_game():
    """The PC version with its largest files empty: they have their size and take no room."""
    if GAME.exists():
        return
    unfinished = GAME.with_name('unfinished')
    shutil.rmtree(unfinished, ignore_errors=True)
    real = paths.pc()
    for path in [paths.pc_program(), *real.glob('*.*'), *(real / 'sound').glob('*.pck')]:
        to = unfinished / path.relative_to(real.parent)
        to.parent.mkdir(parents=True, exist_ok=True)
        if path.name.startswith(('GameAssets.M', 'Streams')):
            with open(to, 'wb') as file:
                file.truncate(path.stat().st_size)
        else:
            subprocess.run(['cp', '-c', path, to], check=True)
    unfinished.rename(GAME)


def make_packed():
    """Each kind that a Mac can make; a .rar it can't."""
    PACKED.mkdir(exist_ok=True)
    kinds = {
        'deflated.zip': ['zip', '-q', '-1', '-r', '{to}', 'SASRT'],
        'stored.zip': ['zip', '-q', '-0', '-r', '{to}', 'SASRT/ASN_App_PcDx9_Final.exe', 'SASRT/Data/GameData.toc'],
        'game.7z': ['bsdtar', '--format', '7zip', '--options', 'compression=deflate,compression-level=1', '-cf', '{to}', 'SASRT'],
        'game.tar.gz': ['bsdtar', '--options', 'compression-level=1', '-czf', '{to}', 'SASRT'],
    }

    def make(name):
        to = PACKED / name
        if not to.exists():
            unfinished = to.with_name('new_' + name)
            unfinished.unlink(missing_ok=True)
            subprocess.run([part.format(to=unfinished) for part in kinds[name]], cwd=GAME.parent, check=True)
            unfinished.rename(to)

    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        list(pool.map(make, kinds))
    if not (PACKED / 'outer/note.txt').exists():
        both = PACKED / 'outer'
        both.mkdir(exist_ok=True)
        subprocess.run(['cp', '-c', PACKED / 'deflated.zip', both / 'My game.zip'], check=True)
        subprocess.run(['cp', '-c', paths.ipa(), both / 'sonic.ipa'], check=True)
        (both / 'note.txt').write_text('nothing')


def differences(app, game):
    """What the app has that isn't as in the original."""
    copied = app / 'Documents/SASRT-PC'
    wrong = []
    for path in sorted(game.rglob('*')):
        name = path.relative_to(game)
        is_wanted = path.is_file() and (len(name.parts) == 1 and name.name == paths.PC_PROGRAM or name.parts[0] == 'Data' and (
            len(name.parts) == 2 or path.suffix in ('.pck', '.usm') and len(name.parts) == 3))
        if is_wanted and subprocess.run(['cmp', '-s', path, copied / name]).returncode:
            wrong.append(str(name))
    return wrong


def test(name, chosen, game=GAME, is_good=True):
    app = OUT / 'apps' / name
    shutil.rmtree(app, ignore_errors=True)
    result = run(PROGRAM, app, *chosen)
    wrong = differences(app, game) if is_good else []
    is_right = (result.returncode == 0) == is_good and not wrong
    text = f'==== {name}: {"right" if is_right else "WRONG"} {wrong}\n{result.stdout}{result.stderr}'
    shutil.rmtree(app, ignore_errors=True)
    return is_right, text


def clone(source, to):
    to.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['cp', '-Rc', source, to], check=True)
    return to


def cut_off(path):
    with open(path, 'r+b') as file:
        file.truncate(path.stat().st_size // 2)


def make_another(program):
    """As large, but something that the app takes out of it isn't the same."""
    with open(program, 'r+b') as file:
        file.seek(6659200)
        file.write(b'another')


def test_deleting():
    """The player's own copy goes, but nothing else that is beside it."""
    app, own = OUT / 'apps/deleting', OUT / 'own_copy'
    for folder in (app, own):
        shutil.rmtree(folder, ignore_errors=True)
    clone(GAME, own / 'SASRT')
    clone(paths.ipa(), own / 'sonic.ipa')
    (own / 'SASRT/mine.txt').write_text('mine')
    result = run(PROGRAM, app, own / 'SASRT', own / 'sonic.ipa', '--delete')
    left = [path.name for path in own.rglob('*') if path.is_file()]
    wrong = differences(app, GAME)
    own_folder = run(PROGRAM, app, app / 'Documents/SASRT-PC', '--delete')  # (what the app itself uses stays)
    wrong += differences(app, GAME)
    is_right = not result.returncode and not own_folder.returncode and left == ['mine.txt'] and not wrong
    shutil.rmtree(app)
    shutil.rmtree(own)
    return is_right, f'==== deleting: {is_right} left {left}, wrong {wrong}\n{result.stdout}{own_folder.stdout}'


def test_broken_off():
    """A copy that was broken off goes on; and a folder that somebody is still filling isn't taken for a whole one."""
    app = OUT / 'apps/broken_off'
    shutil.rmtree(app, ignore_errors=True)
    there = clone(GAME, app / 'Documents/SASRT-PC')
    cut_off(there / 'Data/GameData.M00')
    unfinished = run(PROGRAM, app)
    (there / 'Data/GameAssets.toc').unlink()
    make_another(there / paths.PC_PROGRAM)
    result = run(PROGRAM, app, GAME)
    wrong = differences(app, GAME)
    is_right = 'GameData.M00 is missing or cut off' in unfinished.stdout and not result.returncode and not wrong
    shutil.rmtree(app)
    return is_right, f'==== broken off: {is_right} {wrong}\n{unfinished.stdout}{result.stdout}'


def test_damaged():
    """A game that is cut off, and one with another program."""
    texts, is_right = '', True
    for name, says in (('Data/GameData.M00', 'missing or cut off'), (paths.PC_PROGRAM, 'another one than the app needs')):
        game = clone(GAME, OUT / 'damaged/SASRT')
        if says.startswith('another'):
            make_another(game / name)
        else:
            cut_off(game / name)
        result = run(PROGRAM, OUT / 'apps/damaged', game)
        is_right &= result.returncode != 0 and says in result.stdout
        texts += result.stdout
        shutil.rmtree(game.parent)
    return is_right, f'==== damaged: {is_right}\n{texts}'


def tests():
    ipa = paths.ipa()
    return {
        'folder': ([GAME, ipa], GAME),
        'whole_game': ([paths.pc().parent, ipa], paths.pc().parent),
        'data_folder_above': ([GAME.parent], GAME),
        'deflated_zip': ([PACKED / 'deflated.zip'], GAME),
        '7z': ([PACKED / 'game.7z', ipa], GAME),
        'tar_gz': ([PACKED / 'game.tar.gz'], GAME),
        'both_in_one_folder': ([PACKED / 'outer'], GAME),
        'ios_version_first': ([ipa, GAME], GAME),
        'not_the_game': ([PORT / 'scripts'], None),
        'not_packed': ([PORT / 'NOTES.md'], None),
        'too_little': ([PACKED / 'stored.zip'], None),
    }


def main():
    build()
    make_game()
    make_packed()
    more = {'deleting': test_deleting, 'broken_off': test_broken_off, 'damaged': test_damaged}
    every = {**{name: functools.partial(test, name, chosen, game, game is not None) for name, (chosen, game) in tests().items()}, **more}
    wanted = {name: each for name, each in every.items() if len(sys.argv) < 2 or name in sys.argv[1:]}
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        results = [each.result() for each in [pool.submit(each) for each in wanted.values()]]
    for is_right, text in results:
        if not is_right or len(wanted) < len(every):
            print(text)
    print(f'{sum(is_right for is_right, _ in results)} of {len(results)} right')
    sys.exit(0 if all(is_right for is_right, _ in results) else 1)


if __name__ == '__main__':
    main()
