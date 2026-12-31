"""Writes patches/dxvk.patch: what the port changes in DXVK, whose own source isn't in this repository.

third_party/dxvk has a history of its own (build.py makes it): it starts with DXVK as it was fetched, and everything since
is the port's. Run this after a change there, and commit the patch with it.

usage: python scripts/dxvk_patch.py
"""
import subprocess

from common import PORT

DXVK = PORT / 'third_party/dxvk'
PATCH = PORT / 'patches/dxvk.patch'


def git(*arguments):
    return subprocess.run(['git', '-c', 'core.autocrlf=false', '-c', 'core.safecrlf=false', *arguments], cwd=DXVK, check=True,
                          capture_output=True).stdout


def changes():
    """All of them, also those that aren't committed yet."""
    git('add', '--intent-to-add', '.')  # so that new files are in it
    as_fetched = git('rev-list', '--max-parents=0', 'HEAD').decode().strip()
    return git('diff', '--no-color', '--no-ext-diff', as_fetched)


def main():
    PATCH.parent.mkdir(exist_ok=True)
    PATCH.write_bytes(changes())
    print(PATCH.relative_to(PORT), PATCH.stat().st_size, 'bytes')


if __name__ == '__main__':
    main()
