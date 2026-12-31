"""Makes build/apk/sasrt.apk from the built libraries, the game's image and app/.

Nothing out of either version of the game goes in: the app takes what it needs from the player's own copies, on the
device (host/art). check_apk.py looks whether that is so.

The version and the page where new versions are come from release.json. It is signed with the key in ../release-key when
that is there, else with one made here. Also signs what the app becomes on a player's device (own_package.py).

usage: python scripts/build_apk.py [install]     (install: on the connected device; a real one before the emulator)
"""
import hashlib
import json
import os
import shutil
import struct
import sys
import typing
import zipfile
import zlib

import own_package
import take_out
from common import ADB, BUILD, PORT, RE_TRANSFORMED, SDK, TOOLCHAIN, run

APP = PORT / 'app'
OUT = BUILD / 'apk'
WORK = OUT / 'work'
APK = OUT / 'sasrt.apk'
RELEASE_KEY = PORT.parent / 'release-key'


class SigningKey(typing.NamedTuple):
    store: object
    password: str  # as keytool and apksigner take it, without showing it
    alias: str


class Version(typing.NamedTuple):
    name: str
    code: int


def newest(folder):
    return sorted((SDK / folder).iterdir())[-1]


def must(*command):
    """Runs a program that has to succeed, and returns what it printed."""
    result = run(*command)
    if result.returncode:
        sys.exit(f'{command[0]}: {result.stdout[-3000:]}{result.stderr[-3000:]}')
    return result.stdout


def aapt2(*arguments):
    must(newest('build-tools') / 'aapt2.exe', *arguments)


def android_jar():
    return newest('platforms') / 'android.jar'


def read_release():
    """The version, and the pages that the app knows: the newest release, the reports and the list of known problems.
    (Another version or other pages only for a test.)"""
    release = json.loads((PORT / 'release.json').read_text(encoding='utf-8'))
    version_name = os.environ.get('SASRT_VERSION', release['version'])
    numbers = [int(part) for part in version_name.split('.')]
    assert len(numbers) < 4 and all(0 <= number < 100 for number in numbers)
    code = sum(number * weight for number, weight in zip(numbers, (10000, 100, 1)))
    github = release['github']
    pages = {
        'updates': f'https://api.github.com/repos/{github}/releases/latest',
        'reports': f'https://github.com/{github}/issues',
        'known': f'https://raw.githubusercontent.com/{github}/main/android-port/known_problems.json',
    }
    for name in pages:
        pages[name] = os.environ.get(f'SASRT_{name.upper()}', pages[name] if github else '')
    return Version(version_name, code), pages


def signing_key():
    store = RELEASE_KEY / 'sasrt.jks'
    if store.exists():
        print('signed with the release key')
        return SigningKey(store, f'file:{RELEASE_KEY / "password.txt"}', 'sasrt')
    print('signed with a key of this folder: such an app cannot update one that was signed with another')
    store = APP / 'key.jks'
    if not store.exists():
        must('keytool', '-genkeypair', '-keystore', store, '-storepass', 'android', '-keypass', 'android', '-alias', 'port',
             '-keyalg', 'RSA', '-keysize', '3072', '-validity', '20000', '-dname', 'CN=port')
    return SigningKey(store, 'pass:android', 'port')


def certificate_sum(key):
    """Tells the app who made it: it takes updates from the same maker only."""
    certificate = WORK / 'maker.der'
    kind, _, value = key.password.partition(':')
    password = ('-storepass:file', value) if kind == 'file' else ('-storepass', value)
    must('keytool', '-exportcert', '-keystore', key.store, *password, '-alias', key.alias, '-file', certificate)
    return hashlib.sha256(certificate.read_bytes()).hexdigest()


def small_picture():
    """A 4 x 4 .png of one colour, that becomes the player's own icon on the device (Own.java)."""
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    row = b'\0' + b'\x14\x50\xb0' * 4
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 4, 4, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(row * 4, 9)) + chunk(b'IEND', b''))


def compile_resources(texts):
    """Everything of app/res and the values made here, ready to link."""
    (WORK / 'values').mkdir()
    (WORK / 'values/release.xml').write_text(
        '<resources>' + ''.join(f'<string name="{name}" translatable="false">{text}</string>' for name, text in texts.items())
        + '</resources>')
    (WORK / 'drawable-nodpi').mkdir()
    (WORK / 'drawable-nodpi/own_icon.png').write_bytes(small_picture())
    aapt2('compile', '--dir', APP / 'res', '-o', WORK / 'res.zip')
    aapt2('compile', WORK / 'values/release.xml', '-o', WORK)
    aapt2('compile', WORK / 'drawable-nodpi/own_icon.png', '-o', WORK)
    return [WORK / 'res.zip', WORK / 'values_release.arsc.flat', WORK / 'drawable-nodpi_own_icon.png.flat']


def link_resources(name, manifest, resources, version, *options):
    """An apk with only the manifest and the resources in it."""
    folder = WORK / name
    folder.mkdir()
    (folder / 'AndroidManifest.xml').write_text(manifest, encoding='utf-8')
    target = WORK / f'{name}.apk'
    aapt2('link', '-I', android_jar(), '--manifest', folder / 'AndroidManifest.xml', *options,
          '--version-code', version.code, '--version-name', version.name, '-o', target, *resources)
    return target


def own_manifest(manifest):
    """The manifest of the app as it becomes on the device, with the player's own icon (OwnPackage.java)."""
    own = manifest.replace('android:icon="@mipmap/icon"', 'android:icon="@mipmap/own"')
    assert own != manifest
    return own


def compile_java():
    classes = WORK / 'classes'
    classes.mkdir()
    must('javac', '-encoding', 'UTF-8', '--release', '17', '-Xlint:-options', '-cp', android_jar(), '-d', classes,
         *(APP / 'java').rglob('*.java'))
    packed = shutil.make_archive(WORK / 'classes', 'zip', classes)  # (all their names together are too long for a command)
    must(newest('build-tools') / 'd8.bat', '--min-api', '28', '--lib', android_jar(), '--output', WORK, packed)
    return WORK / 'classes.dex'


def licenses():
    """What is in the app, and by whose leave."""
    game = ('The game: Re-Transformed (https://github.com/Tyaap/Re-Transformed), changed for Android; and the rest of this app. '
            'The source comes with every release.')
    parts = {
        game: RE_TRANSFORMED / 'LICENSE.txt',
        'SMAA': RE_TRANSFORMED / 'recon/ExternalLibraries/smaa/LICENSE.txt',
        'DXVK': PORT / 'third_party/dxvk/LICENSE',
        'jxrlib': PORT / 'host/libraries/jxr/LICENSE',
        'libarchive': PORT / 'host/libraries/libarchive/COPYING',
        'liblzma': PORT / 'host/libraries/liblzma/COPYING.0BSD',
        'libadrenotools': PORT / 'host/libraries/adrenotools/LICENSE',
        'linkernsbypass': PORT / 'host/libraries/adrenotools/linkernsbypass/LICENSE',
    }
    texts = [f'{"=" * 20} {name}\n\n{path.read_text(encoding="utf-8", errors="replace").strip()}' for name, path in parts.items()]
    return '\n\n'.join(texts) + '\n'


def add_contents(apk, own_manifest_data):
    """The code, the game's image and the port's own files. The libraries aren't packed: the system maps them as they are."""
    with zipfile.ZipFile(apk, 'a') as archive:
        def packed(path, name):
            archive.write(path, name, zipfile.ZIP_DEFLATED)

        packed(compile_java(), 'classes.dex')
        for library in (BUILD / 'host/libsasrt.so', BUILD / 'justvk/libjustvk.so', BUILD / 'dxvk/libdxvk_d3d9.so',
                        BUILD / 'host/libhook_impl.so', BUILD / 'host/libmain_hook.so'):
            stripped = WORK / library.name
            must(TOOLCHAIN / 'bin/llvm-strip.exe', '--strip-unneeded', '-o', stripped, library)
            archive.write(stripped, f'lib/arm64-v8a/{library.name}', zipfile.ZIP_STORED)
        archive.writestr('assets/own_manifest.bin', own_manifest_data, zipfile.ZIP_DEFLATED)
        packed(APP / 'assets/credits.txt', 'assets/credits.txt')
        archive.writestr('assets/licenses.txt', licenses(), zipfile.ZIP_DEFLATED)
        for shader in sorted((BUILD / 'shaders').glob('*.cso')):  # (make_shaders.py)
            packed(shader, f'assets/own/shaders/{shader.name}')
        for path in (take_out.OUT / 'game.so', take_out.OUT / 'holes.bin', BUILD / 'game.so.map'):
            packed(path, f'assets/{path.name}')


def align(unaligned, target):
    target.unlink(missing_ok=True)
    must(newest('build-tools') / 'zipalign.exe', '-P', '16', '4', unaligned, target)


def sign(package, key, *options):
    must(newest('build-tools') / 'apksigner.bat', 'sign', '--ks', key.store, '--ks-pass', key.password, '--ks-key-alias', key.alias,
         *options, package)


def finish(shared, key):
    """Adds the signatures for the app with the player's icon to the shared one, and signs that itself."""
    aligned = WORK / 'aligned.apk'
    align(shared, aligned)
    # as they are: the device makes them in the same way, and a signature between the files (v1) can't be there yet
    maker = own_package.Maker(own_package.Tools(WORK, must, lambda package, signed: sign(
        package, key, '--v1-signing-enabled', 'false', '--alignment-preserved', 'true', '--out', signed)))
    with zipfile.ZipFile(shared, 'a') as archive:
        for name, signature in maker.signatures(aligned).items():
            archive.writestr(name, signature, zipfile.ZIP_DEFLATED)
    align(shared, APK)
    sign(APK, key)
    maker.check(APK)


def install():
    devices = [line.split()[0] for line in must(ADB, 'devices').splitlines()[1:] if line.endswith('device')]
    device = os.environ.get('ANDROID_SERIAL') or sorted(devices, key=lambda name: name.startswith('emulator'))[0]
    print(must(ADB, '-s', device, 'install', '-r', APK).strip(), 'on', device)


def main():
    take_out.main()
    shutil.rmtree(WORK, ignore_errors=True)
    WORK.mkdir(parents=True)
    version, pages = read_release()
    key = signing_key()

    manifest = (APP / 'AndroidManifest.xml').read_text(encoding='utf-8')
    if any(page.startswith('http:') for page in pages.values()):
        manifest = manifest.replace('<application ', '<application android:usesCleartextTraffic="true" ', 1)
        print('A TEST: its pages are', *pages.values())
    resources = compile_resources({**pages, 'maker': certificate_sum(key)})
    shared = link_resources('base', manifest, resources, version)
    own = link_resources('own', own_manifest(manifest), resources, version)
    with zipfile.ZipFile(shared) as shared_apk, zipfile.ZipFile(own) as own_apk:
        assert shared_apk.read('resources.arsc') == own_apk.read('resources.arsc')  # one set of resources serves both
        own_manifest_data = own_apk.read('AndroidManifest.xml')

    add_contents(shared, own_manifest_data)
    finish(shared, key)
    print(APK, 'version', version.name, f'{APK.stat().st_size / 1e6:.1f} MB')
    if 'install' in sys.argv:
        install()


if __name__ == '__main__':
    main()
