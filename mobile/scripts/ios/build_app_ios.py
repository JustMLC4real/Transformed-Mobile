"""Puts the iOS app together, for an iPhone or iPad: build_ios/TransformedMobile.ipa. It isn't signed: SideStore, AltStore
and the like do that with the player's own Apple account. (xcode_project.py puts the same app on a device of the builder's.)

Nothing of the game is in it: take_out_ios.py takes out of game.dylib what is also in the PC version's program. Before it is
shared, check_app_ios.py holds the app against both versions of the game.

usage: python3 scripts/ios/build_app_ios.py
Made first, with SASRT_PLATFORM=ios: build_guest.py, link_guest_ios.py, build_justvk_ios.py, build_justmtl.py and
build_host_ios.py. MoltenVK is in third_party/moltenvk (MoltenVK-ios.tar of
https://github.com/KhronosGroup/MoltenVK/releases, unpacked).
"""
import os
import pathlib
import plistlib
import shutil
import sys

os.environ['SASRT_PLATFORM'] = 'ios'

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, PORT, run, write_text, xcode  # noqa: E402  (it tells where the rest is)
import app_icon  # noqa: E402
import licenses  # noqa: E402
import menu_words  # noqa: E402
import take_out_ios  # noqa: E402
from build_host_ios import APP_PROGRAM  # noqa: E402

MOLTENVK_FOLDER = PORT / 'third_party/moltenvk/MoltenVK'
MOLTENVK = MOLTENVK_FOLDER / 'MoltenVK/dynamic/MoltenVK.xcframework/ios-arm64/MoltenVK.framework'
SHADERS = PORT / 'build/shaders'
PAYLOAD = BUILD / 'app/Payload'
APP = PAYLOAD / 'TransformedMobile.app'
PACKAGE = BUILD.parent / 'TransformedMobile.ipa'
IDENTIFIER = 'nl.sasrt.app'


def write_reason():
    """Why the app wants to reach the player's own network, in each language; in Info.plist it is in English."""
    texts = next(row for row in menu_words.ONLY_IOS if row[0] == menu_words.LOCAL_NETWORK)
    for code, text in zip(menu_words.LANGUAGE_CODES, texts):
        folder = APP / f'{code}.lproj'
        folder.mkdir()
        (folder / 'InfoPlist.strings').write_bytes(plistlib.dumps({'NSLocalNetworkUsageDescription': text}, fmt=plistlib.FMT_BINARY))


def gather():
    shutil.rmtree(PAYLOAD.parent, ignore_errors=True)
    frameworks = APP / 'Frameworks'
    frameworks.mkdir(parents=True)
    run(xcode('-f', 'strip'), '-S', '-o', APP / APP_PROGRAM.name, APP_PROGRAM, check=True)  # (that has where it was built)
    properties = (PORT / 'ios/Info.plist').read_text(encoding='utf-8')
    write_text(APP / 'Info.plist', properties.replace('$(PRODUCT_BUNDLE_IDENTIFIER)', IDENTIFIER))
    for library in (take_out_ios.OUT / 'game.dylib', BUILD / 'justvk/libjustvk.dylib', BUILD / 'justmtl/libjustmtl.dylib'):
        shutil.copy2(library, frameworks)
    shutil.copy2(take_out_ios.OUT / 'holes.bin', APP)
    shutil.copytree(MOLTENVK, frameworks / MOLTENVK.name)
    shutil.copy2(PORT / 'android/assets/credits.txt', APP)
    write_text(APP / 'licenses.txt', licenses.text('iOS', {
        'libarchive': PORT / 'host/libraries/libarchive/COPYING',
        'liblzma': PORT / 'host/libraries/liblzma/COPYING.0BSD',
        'MoltenVK, and SPIRV-Cross and SPIRV-Tools in it': MOLTENVK_FOLDER / 'LICENSE',
        'cereal, in MoltenVK': PORT / 'ios/cereal_license.txt',
    }))
    write_reason()
    app_icon.draw(APP)
    shutil.copytree(SHADERS, APP / 'shaders', ignore=lambda _, names: [name for name in names if not name.endswith('.cso')])


def main():
    take_out_ios.main()
    gather()
    PACKAGE.unlink(missing_ok=True)
    result = run('ditto', '-c', '-k', '--norsrc', '--keepParent', PAYLOAD, PACKAGE)
    if result.returncode:
        sys.exit(result.stderr)
    print(f'{PACKAGE}, {PACKAGE.stat().st_size / 1e6:.1f} MB')


if __name__ == '__main__':
    main()
