"""Looks whether the app calls something that the oldest Android it runs on doesn't have, by the list in the Android SDK.

A call that only newer versions get to (behind `Build.VERSION.SDK_INT >= ...`) is right: such methods are listed with the
version they need, to look at. Run scripts/android/build_apk.py first.

usage: python dev/android/check_android_versions.py
"""
import pathlib
import re
import sys
from xml.etree import ElementTree

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
import common  # noqa: E402,F401  (it tells where the rest is)
from build_apk import APP, WORK, must, newest  # noqa: E402


def oldest_version():
    return int(re.search(r'minSdkVersion="(\d+)"', (APP / 'AndroidManifest.xml').read_text(encoding='utf-8'))[1])


def read_list():
    """By class: the version it came with, what it extends or implements, and the versions of its methods."""
    classes = {}
    for entry in ElementTree.parse(newest('platforms') / 'data/api-versions.xml').getroot().iter('class'):
        since = int(entry.get('since', '1').split('.')[0])
        parents = [part.get('name') for part in entry if part.tag in ('extends', 'implements')]
        methods = {part.get('name'): int(part.get('since', str(since)).split('.')[0]) for part in entry if part.tag == 'method'}
        classes[entry.get('name')] = since, parents, methods
    return classes


def needed_version(classes, name, method):
    """The first version in which this class has this method, from itself or what it is based on; None: not Android's."""
    if name not in classes:
        return None
    since, parents, methods = classes[name]
    found = [methods[method]] if method in methods else []
    found += [version for parent in parents if (version := needed_version(classes, parent, method))]
    return max(since, min(found)) if found else None


def main():
    oldest, classes = oldest_version(), read_list()
    dump = must(newest('build-tools') / 'dexdump.exe', '-d', WORK / 'classes.dex')
    # (the app's own classes, so that what they have from Android's is known when it is called as theirs)
    for name, parent in re.findall(r"Class descriptor  : 'L([^;]+);'.*?Superclass        : 'L([^;]+);'", dump, flags=re.S):
        classes.setdefault(name, (1, [parent], {}))
    caller, newer = '', set()
    for line in dump.splitlines():
        if start := re.search(r'\|\[\w+\] (\S+?):', line):
            caller = start[1]
        elif call := re.search(r'invoke-\S+ \{.*\}, L([^;]+);\.([^:]+):(\S+)', line):
            version = needed_version(classes, call[1], call[2] + call[3])
            if version and version > oldest:
                newer.add((version, f'{call[1]}.{call[2]}', caller))
    print(f'the app runs on Android API {oldest} and newer; these calls need more:')
    for version, method, place in sorted(newer):
        print(f'  {version}  {method}   in {place}')


if __name__ == '__main__':
    main()
