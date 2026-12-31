"""Signs the app with the icon of the iOS version, or of the PC version, beforehand, for the shared app to become that on a player's device.

The app may not have that icon in it, and the key stays on this computer. But the app with the icon is the same for all
players with the same version. So it is made here too, for each iOS version that the builder has (paths.py) and for the PC
version, and signed;
of that only the signature goes into the shared app. The device makes the same app and puts the signature in it
(OwnPackage.java). It fits nothing else, so nobody can do anything else with it.
"""
import pathlib
import re
import shutil
import sys
import typing
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import PORT, run  # noqa: E402  (it tells where the rest is)
import paths  # noqa: E402

# What the app looks for in an iOS version (IosVersion.java): the picture for iTunes, and the largest one of the app itself.
ICONS = (re.compile(r'(.*/)?iTunesArtwork(@2x)?'), re.compile(r'(.*/)?[^/]+\.app/AppIcon[^/]*\.png'))


class Tools(typing.NamedTuple):
    folder: object  # to work in
    must: typing.Callable  # runs a program that has to succeed
    sign: typing.Callable  # (package, signed package)


def known_icons():
    """The icons of all iOS versions on this computer, each once."""
    icons = {}
    for ipa in paths.all_ipas():
        with zipfile.ZipFile(ipa) as archive:
            for pattern in ICONS:
                found = [entry for entry in archive.infolist() if pattern.fullmatch(entry.filename)]
                if found:
                    icons[archive.read(max(found, key=lambda entry: entry.file_size))] = None
    return list(icons)


def end_of_files(package):
    """Where the list of a zip begins."""
    end = package.rindex(b'PK\x05\x06')
    return int.from_bytes(package[end + 16:end + 20], 'little')


class Maker:
    """Makes the apps with the icons out of the shared one."""

    def __init__(self, tools):
        self.tools = tools
        self.classes = tools.folder / 'own_classes'
        tools.must('javac', '-encoding', 'UTF-8', '--release', '17', '-sourcepath', PORT / 'android/java', '-d', self.classes,
                   PORT / 'scripts/android/java/MakeOwnPackage.java')
        self.icons = []
        for number, icon in enumerate(known_icons()):
            path = tools.folder / f'icon{number}'
            path.write_bytes(icon)
            self.icons.append(path)
        self.program = tools.folder / 'icon_pc'  # (its icon is taken out of it as on the device: ProgramIcon.java)
        shutil.copyfile(paths.pc_program(), self.program)

    def make(self, shared, icon, target, *options):
        """The name of the signature that belongs to it."""
        result = run('java', '-cp', self.classes, 'nl.sasrt.install.MakeOwnPackage', shared, icon, target, *options)
        if result.returncode:
            sys.exit(f'the app with an icon: {result.stdout}{result.stderr}')
        return result.stdout.strip()

    def signed(self, icon):
        return self.tools.folder / f'own_{icon.name}.apk'

    def signatures(self, shared):
        """The files to add to the shared app: {name: signature}."""
        found = {}
        for icon in (*self.icons, self.program):
            if icon == self.program and found:  # that app keeps the others (OwnPackage.java)
                with_others = self.tools.folder / 'with_others.apk'
                shutil.copyfile(shared, with_others)
                with zipfile.ZipFile(with_others, 'a') as archive:
                    for name, signature in found.items():
                        archive.writestr(name, signature, zipfile.ZIP_DEFLATED)
                shared = with_others
            unsigned = self.tools.folder / f'unsigned_{icon.name}.apk'
            name = self.make(shared, icon, unsigned, 'unsigned')
            self.tools.sign(unsigned, self.signed(icon))
            before, after = unsigned.read_bytes(), self.signed(icon).read_bytes()
            files = end_of_files(before)
            assert after[:files] == before[:files], 'signing changed the files'
            found[name] = after[files:end_of_files(after)]
        return found

    def check(self, shared):
        """Does as a device does with the finished shared app: the same has to come out as what was signed."""
        steps = [(shared, icon) for icon in (*self.icons, self.program)]
        steps += [(self.signed(self.program), icon) for icon in self.icons]  # who chooses an iOS version later
        for source, icon in steps:
            again = self.tools.folder / 'again.apk'
            self.make(source, icon, again)
            if again.read_bytes() != self.signed(icon).read_bytes():
                sys.exit(f'STOPPED: a device would not make the same app as was signed here ({icon.name} from {source.name})')
        print(f'signed beforehand for {len(self.icons) + 1} icons')
