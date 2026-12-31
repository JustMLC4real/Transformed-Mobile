"""Where the builder's own two copies of the game are. Both are required: nothing of either comes with this source.

Taken from, whichever is there first: SASRT_IPA and SASRT_PC in the environment, or paths.json, which
`python build.py --ipa ... --pc ...` writes.

usage: python scripts/paths.py     (checks both)
"""
import json
import os
import pathlib
import sys
import zipfile

from common import PORT

SAVED = PORT / 'paths.json'
IPA_DATA = 'Payload/SegaSonicTransformed.app/data/pack/data/'
PC_PROGRAM = 'ASN_App_PcDx9_Final.exe'
NEEDED_IN_IPA = [IPA_DATA + 'common.toc']
NEEDED_IN_PC_DATA = ['Frontend.toc', 'Frontend.M00', 'GameAssets.toc', 'GameData.toc', 'sound/SoundBanks.pck',
                     'sound/StreamsMulti.pck', '../' + PC_PROGRAM]
HOW = r'''
This builds only with your own copies of the game:
  1. the iOS version of Sonic & All-Stars Racing Transformed, as an .ipa file (touch buttons and race screen)
  2. the PC version from Steam, its installed folder (everything else)
Point to them once:
  python build.py --ipa "C:\path\to\game.ipa" --pc "C:\...\steamapps\common\Sonic & All-Stars Racing Transformed"
'''


def stop(why):
    sys.exit(f'STOPPED: {why}\n{HOW}')


def saved():
    return json.loads(SAVED.read_text(encoding='utf-8')) if SAVED.exists() else {}


def remember(ipa_path=None, pc_path=None, more_ipas=None):
    """Keeps the given places for the next time."""
    places = saved()
    if ipa_path:
        places['ipa'] = str(pathlib.Path(ipa_path).resolve())
    if pc_path:
        places['pc'] = str(pathlib.Path(pc_path).resolve())
    if more_ipas:
        places['more_ipas'] = [str(pathlib.Path(path).resolve()) for path in more_ipas]
    if ipa_path or pc_path or more_ipas:
        SAVED.write_text(json.dumps(places, indent=1, ensure_ascii=False), encoding='utf-8')


def ipa():
    """The iOS version's .ipa file."""
    given = os.environ.get('SASRT_IPA') or saved().get('ipa')
    if not given:
        stop('no iOS version (.ipa) given.')
    path = pathlib.Path(given)
    if not path.is_file():
        stop(f'the iOS version is not there: {path}')
    if not zipfile.is_zipfile(path):
        stop(f'this is not an .ipa file: {path}')
    with zipfile.ZipFile(path) as archive:
        inside = set(archive.namelist())
    missing = [name for name in NEEDED_IN_IPA if name not in inside]
    if missing:
        stop(f'this .ipa is not Sonic & All-Stars Racing Transformed, or not a whole one ({missing[0]} is missing): {path}')
    return path


def all_ipas():
    """That one, and the other iOS versions whose icon the app has to know (own_package.py)."""
    return [ipa(), *(path for path in map(pathlib.Path, saved().get('more_ipas', [])) if path.is_file())]


def pc():
    """The Data folder of the PC version."""
    given = os.environ.get('SASRT_PC') or saved().get('pc')
    if not given:
        stop('no PC version given.')
    path = pathlib.Path(given)
    if path.name.lower() != 'data':
        path = path / 'Data'
    if not path.is_dir():
        stop(f'the PC version is not there: {path}')
    missing = [name for name in NEEDED_IN_PC_DATA if not (path / name).is_file()]
    if missing:
        stop(f'the PC version is not complete ({missing[0]} is missing): {path}')
    return path


def pc_program():
    return pc().parent / PC_PROGRAM


if __name__ == '__main__':
    print(f'iOS version: {ipa()}\nPC version:  {pc()}')
