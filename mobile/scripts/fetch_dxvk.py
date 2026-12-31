"""Downloads the DXVK 3.2.1 source, its pinned submodules and the Direct3D headers (GitHub), checks the SHA-256 of each
and unpacks them.

usage: python scripts/fetch_dxvk.py [folder]     (third_party/dxvk, unless another is given)
"""
import concurrent.futures
import hashlib
import pathlib
import re
import sys
import tarfile
import typing
import urllib.request

from common import PORT, RE_TRANSFORMED

DOWNLOADS = PORT / 'third_party/_dl'


class Part(typing.NamedTuple):
    name: str
    folder: str
    url: str
    sha256: str


# The Direct3D headers for other compilers than Microsoft's: Windows has its own, so Re-Transformed's list lacks them.
HEADERS = Part('dxheaders', 'include/native/directx',
               'https://github.com/Joshua-Ashton/mingw-directx-headers/archive/9df86f2341616ef1888ae59919feaa6d4fad693d.tar.gz',
               '9c1b8bbfd2d6c758fac4d93c2808a46bc1eee429fe656b4f21b29e02615aa8aa')


def parts():
    """The parts Re-Transformed builds DXVK from, read from its own setup script, and the headers."""
    setup = (RE_TRANSFORMED / 'tools/setup.ps1').read_text(encoding='utf-8-sig')
    block = setup[setup.index('DXVK_PARTS'):setup.index('GLSLANG_URL')]
    found = re.findall(r"Name = '([^']+)'; Path = '([^']*)'\s*;?\s*Url = '([^']+)'\s*;?\s*Sha256 = '([0-9a-f]{64})'", block)
    assert len(found) >= 5, len(found)
    return [Part(*fields) for fields in found] + [HEADERS]


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def download(part):
    path = DOWNLOADS / (part.name + '.tar.gz')
    if not path.exists() or sha256(path) != part.sha256:
        path.write_bytes(urllib.request.urlopen(part.url, timeout=60).read())
    if sha256(path) != part.sha256:
        sys.exit(f'hash mismatch: {part.name} {sha256(path)}')
    return path


def unpack(archive_path, folder):
    """Unpacks without the archive's own top folder."""
    folder.mkdir(parents=True, exist_ok=True)
    with tarfile.open(archive_path) as archive:
        members = []
        for member in archive.getmembers():
            if '/' in member.name:
                member.name = member.name.split('/', 1)[1]
                members.append(member)
        archive.extractall(folder, members, filter='data')


def main():
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else PORT / 'third_party/dxvk'
    DOWNLOADS.mkdir(parents=True, exist_ok=True)
    wanted = parts()
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        archives = dict(zip(wanted, pool.map(download, wanted)))
    for part in sorted(wanted, key=lambda part: len(part.folder)):  # the outer folders first
        unpack(archives[part], out / part.folder.replace('\\', '/'))
        print('ok', part.name, archives[part].stat().st_size)


if __name__ == '__main__':
    main()
