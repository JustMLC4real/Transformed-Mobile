"""Looks whether the iOS app is fit to be passed on, as check_apk.py does for Android: only the files that belong in it, not the
builder's name, and nothing out of the PC or iOS version of the game. Takes about a minute.

usage: python3 scripts/ios/check_app_ios.py [app or .ipa]     (else build_ios/TransformedMobile.ipa)
"""
import os
import pathlib
import re
import sys
import tempfile
import zipfile

os.environ['SASRT_PLATFORM'] = 'ios'

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, run, write_text  # noqa: E402  (it tells where the rest is)
import paths  # noqa: E402
import program_keys  # noqa: E402
from take_out_ios import finder  # noqa: E402

BELONGS = re.compile(
    r'TransformedMobile|Info\.plist|holes\.bin|(credits|licenses)\.txt|AppIcon[\w@~.]+\.png|shaders/[0-9a-f]{16}\.cso'
    r'|(en|nl|fr|de|it|es)\.lproj/InfoPlist\.strings|Frameworks/(game|libjustvk|libjustmtl)\.dylib|Frameworks/MoltenVK\.framework/(MoltenVK|Info\.plist)')
IOS_PROGRAM = 'SegaSonicTransformed'


def allowed(original):
    """How many pieces may be the same. The programs share names, compilers and small sums with the translated source, which is
    Re-Transformed's own; the game's files may have nothing in the app but chance."""
    if original == IOS_PROGRAM:
        return float('inf')
    return 200 if original == paths.PC_PROGRAM else 8


def unpack(package, folder):
    with zipfile.ZipFile(package) as archive:
        archive.extractall(folder)
    return folder


def files_in(folder):
    return [path for path in sorted(folder.rglob('*')) if path.is_file()]


def check_files(app):
    """What is wrong with the files themselves: strangers, and the builder's name."""
    wrong = []
    home = pathlib.Path.home()
    words = {home.name.lower(), str(home).lower()}
    private = [re.compile(rb'(?<![a-z])' + re.escape(word.encode()) + rb'(?![a-z])') for word in words]
    for path in files_in(app):
        name = str(path.relative_to(app))
        if not BELONGS.fullmatch(name):
            wrong.append(f'does not belong in it: {name}')
        if any(word.search(path.read_bytes().lower()) for word in private):
            wrong.append(f"has the builder's name in it: {name}")
    return wrong


def own_files(app):
    """All but MoltenVK, which is as Khronos made it."""
    return [path for path in files_in(app) if 'MoltenVK.framework' not in path.parts]


def find_originals(app, ios_version, work):
    shared, originals = work / 'shared.txt', work / 'originals.txt'
    game = [*files_in(paths.pc()), paths.pc_program(), *files_in(ios_version)]
    write_text(shared, '\n'.join(map(str, own_files(app))))
    write_text(originals, '\n'.join(map(str, game)))
    result = run(finder('find_originals'), shared, originals)
    if result.returncode:
        sys.exit(f'The search went wrong: {result.stderr[:2000]}')
    size = sum(path.stat().st_size for path in game)
    print(f'{len(own_files(app))} files in the app held against {len(game)} of the game, {size / 1e9:.1f} GB')
    wrong = []
    for line in result.stdout.splitlines():
        count, at, file, original = line.split('\t')
        example = pathlib.Path(file).read_bytes()[int(at):int(at) + 64]
        name = pathlib.Path(original).name
        found = f'{count} pieces of {name} in {pathlib.Path(file).relative_to(app)}'
        print(f'  {found}, such as {int(at):#x}:', example)
        if int(count) > allowed(name):
            wrong.append(found)
    return wrong


def main():
    given = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else BUILD.parent / 'TransformedMobile.ipa')
    with tempfile.TemporaryDirectory(dir=BUILD.parent) as folder:
        work = pathlib.Path(folder)
        app = given if given.is_dir() else next(unpack(given, work / 'app').glob('Payload/*.app'))
        inside = {str(path.relative_to(app)): path.read_bytes() for path in own_files(app)}
        wrong = check_files(app) + program_keys.in_files(inside)  # (too small to stand out among what may be the same)
        wrong += find_originals(app, unpack(paths.ipa(), work / 'ios_version'), work)
    if wrong:
        sys.exit('NOT FIT TO PASS ON:\n  ' + '\n  '.join(wrong))
    print('fit to pass on')


if __name__ == '__main__':
    main()
