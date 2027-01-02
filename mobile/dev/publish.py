"""Makes the history for GitHub (Transformed Mobile) out of the two local ones: that of this folder and that of Re-Transformed.

It starts with one snapshot of Re-Transformed as it was when the port began, which names its author and version; after that
come the port's own commits of both, in the order they were made. A commit that takes over a newer Re-Transformed names its
author and version too. Re-Transformed's own commits aren't in it.

This folder is called android-port there until its commit that parts Android from iOS, and mobile from then on. For
a short while a copy of the list of known problems stayed in android-port, where the apps up to 1.15 look for it.

A merge counts as one commit. When what it takes in was published as a branch before, its message can end with "Published
before, up to <commit>": then the merge has that as its second parent there too, and those commits stay to be seen.

The outcome depends on nothing but those commits, so running it again gives the same history with the newer commits after
it, and a push only adds those. Nothing is sent from here: the outcome is build/github, branch main.

usage: python dev/publish.py [branch]     (of both; else the usual ones)
"""
import os
import pathlib
import re
import subprocess
import sys
import typing

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'scripts'))
import dxvk_patch  # noqa: E402  (in scripts/)
from common import BUILD, PORT, RE_TRANSFORMED  # noqa: E402

OUT = BUILD / 'github'
INDEX = OUT / 'publish_index'
SOURCES = {'port': (PORT, 'main'), 'Re-Transformed': (RE_TRANSFORMED, 'android')}
UPSTREAM = 'origin/enhanced'
CREDIT = '''Re-Transformed is the work of Tyaap: https://github.com/Tyaap/Re-Transformed
Based on its commit {commit} (branch enhanced).'''
SNAPSHOT_MESSAGE = '''Re-Transformed by Tyaap, as it was when this port began

This is not the port's own code. It is a snapshot of the rebuilt source of the
PC version, used with permission under the GPL 3, without its history and
without the game's icon.

''' + CREDIT
OWNER = ('JustMLC4real', '146988216+JustMLC4real@users.noreply.github.com')
# The game's icon, for a Windows build: nothing of the game goes out.
GAMES_OWN = 'Re-Transformed/recon/Game/Build/ASN_App.ico'
OLD_NAME, NEW_NAME = 'android-port', 'mobile'  # of this folder there
KNOWN_PROBLEMS = 'known_problems.json'
LAST_WITH_COPY = '975c6ac94347ef061bae7ae06ca89be48748e259'  # the last commit of this folder with a copy of that under the old name
DEVICE_SERIAL = re.compile(rb'\bZY[0-9A-Z]{8}\b')  # of a phone, in old test scripts: nobody else's business
REMOVED = ('0', '0' * 40)  # what `git update-index` takes as a mode and a name for a file that goes
# In the message of a merge: the last commit of what was merged, where that was published as a branch of its own.
ITS_BRANCH = re.compile(r'^Published before, up to ([0-9a-f]{40})$', re.M)
PRIVATE_WORDS = PORT / 'private_words.txt'  # of this computer: what may be in no file and no message, one on each line


class Commit(typing.NamedTuple):
    time: int
    folder: str
    position: int  # in its own history, for commits of the same second
    name: str


def git(*arguments, folder=OUT, data=None, **variables):
    environment = {**os.environ, 'GIT_INDEX_FILE': str(INDEX), **variables} if folder == OUT else None
    result = subprocess.run(['git', *map(str, arguments)], cwd=folder, input=data or b'', capture_output=True, env=environment)
    if result.returncode:
        sys.exit(f'git {arguments[0]}: {result.stderr.decode(errors="replace")}')
    return result.stdout


def text(*arguments, **options):
    return git(*arguments, **options).decode('utf-8').strip()


def upstream_of(commit):
    """The commit of Re-Transformed that this one of ours builds on."""
    return text('merge-base', commit, UPSTREAM, folder=RE_TRANSFORMED)


def own_commits():
    commits = []
    for name, (folder, branch) in SOURCES.items():
        not_ours = [f'^{UPSTREAM}'] if folder == RE_TRANSFORMED else []
        listed = text('log', '--first-parent', '--reverse', '--format=%ct %H', branch, *not_ours, folder=folder)
        latest = 0
        for position, line in enumerate(listed.splitlines()):
            time, commit = line.split()
            # (never before the one that it follows: that one's files would take the place of this one's)
            latest = max(latest, int(time))
            commits.append(Commit(latest, name, position, commit))
    return sorted(commits)


def name_of_port(commit):
    """What this folder is called there, as it is in this commit."""
    has_parted = text('ls-tree', '--name-only', commit, 'android/AndroidManifest.xml')
    return NEW_NAME if has_parted else OLD_NAME


def has_copy(commit):
    return not text('log', '--format=%h', '-1', f'{LAST_WITH_COPY}..{commit}')


def write_tree(trees, cleaned):
    """Both folders side by side, with the port's README, the licence and the forms for issues on top."""
    git('read-tree', '--empty')
    port = ''
    for source, commit in trees.items():
        folder = source
        if source == 'port':
            folder = port = name_of_port(commit)
        git('read-tree', f'--prefix={folder}/', f'{commit}^{{tree}}')
    entries = {}
    for line in text('ls-files', '-s', '-z').split('\0'):
        if line:
            head, path = line.split('\t', 1)
            entries[path] = head.split()[:2]
    changes = {}
    for path, (mode, blob) in entries.items():
        if port and path.startswith(f'{port}/') and path.endswith(('.sh', '.py')):
            clean = cleaned.get(blob)
            if clean is None:
                original = git('cat-file', 'blob', blob)
                without = DEVICE_SERIAL.sub(b'SERIAL', original)
                clean = blob if without == original else text('hash-object', '-w', '--stdin', data=without)
                cleaned[blob] = clean
            if clean != blob:
                changes[path] = (mode, clean)
    changes[GAMES_OWN] = REMOVED
    changes['LICENSE.txt'] = tuple(entries['Re-Transformed/LICENSE.txt'])
    if f'{port}/BUILDING.md' in entries:  # from then on the README is about the whole
        changes['README.md'] = tuple(entries[f'{port}/README.md'])
        changes[f'{port}/README.md'] = REMOVED
    if port == NEW_NAME and has_copy(trees['port']):
        changes[f'{OLD_NAME}/{KNOWN_PROBLEMS}'] = tuple(entries[f'{port}/{KNOWN_PROBLEMS}'])
    for path, entry in entries.items():
        if path.startswith(f'{port}/.github/'):
            changes[path.removeprefix(f'{port}/')] = tuple(entry)
            changes[path] = REMOVED
    lines = ''.join(f'{mode} {blob}\t{path}\n' for path, (mode, blob) in changes.items())
    git('update-index', '--index-info', data=lines.encode())
    return text('write-tree')


def write_commit(tree, parents, message, time):
    who = {f'GIT_{role}_{what}': value for role in ('AUTHOR', 'COMMITTER')
           for what, value in (('NAME', OWNER[0]), ('EMAIL', OWNER[1]), ('DATE', f'{time} +0100'))}
    return text('commit-tree', tree, *(part for parent in parents for part in ('-p', parent)), data=message.encode(), **who)


def files_with(pattern):
    """The names of the text files that have it in any commit. Each version of a file is read once."""
    names = dict(line.split(' ', 1) for line in text('rev-list', '--objects', 'main').splitlines() if ' ' in line)
    contents = git('cat-file', '--batch', data='\n'.join(names).encode())
    found, at = set(), 0
    while at < len(contents):
        end = contents.index(b'\n', at)
        name, kind, size = contents[at:end].decode().split()
        data = contents[end + 1:end + 1 + int(size)]
        at = end + 2 + int(size)
        if kind == 'blob' and b'\0' not in data[:8000] and pattern.search(data):
            found.add(names[name])
    return sorted(found)


def check():
    """Stops when a private word is in a file or a message of any commit."""
    if not PRIVATE_WORDS.exists():
        sys.exit(f'{PRIVATE_WORDS.name} is missing: write in it what may not be published')
    words = '|'.join(re.escape(word) for word in PRIVATE_WORDS.read_text(encoding='utf-8').split('\n') if word)
    found = '\n'.join(files_with(re.compile(rf'(?<!\w)(?:{words})(?!\w)'.encode(), re.IGNORECASE)))
    found += '\n'.join(re.findall(rf'(?i).*\b(?:{words})\b.*', text('log', '--format=%an %ae %cn %ce %B', 'main')))
    if found:
        sys.exit(f'NOT FIT TO PUBLISH:\n{found[:3000]}')


def main():
    if len(sys.argv) > 1:
        SOURCES.update({name: (folder, sys.argv[1]) for name, (folder, _) in SOURCES.items()})
    if dxvk_patch.PATCH.read_bytes() != dxvk_patch.changes():
        sys.exit('DXVK was changed since: run scripts/dxvk_patch.py, and commit patches/dxvk.patch')
    commits = own_commits()
    if not OUT.exists():
        OUT.mkdir(parents=True)
        git('init', '-q', '-b', 'main')
    for name, (folder, branch) in SOURCES.items():
        git('fetch', '-q', '--no-tags', folder, f'+{branch}:refs/local/{name}')

    first = next(commit for commit in commits if commit.folder == 'Re-Transformed')
    base = upstream_of(first.name)
    trees, cleaned = {'Re-Transformed': base}, {}
    tip = write_commit(write_tree(trees, cleaned), [], SNAPSHOT_MESSAGE.format(commit=base), commits[0].time - 60)
    for commit in commits:
        folder = SOURCES[commit.folder][0]
        author = text('log', '-1', '--format=%an|%ae', commit.name, folder=folder)
        if author != '|'.join(OWNER):
            sys.exit(f'{commit.name} in {commit.folder} is by {author}')
        message = text('log', '-1', '--format=%B', commit.name, folder=folder)
        if commit.folder == 'Re-Transformed' and upstream_of(commit.name) != base:
            base = upstream_of(commit.name)
            message += '\n\n' + CREDIT.format(commit=base)
        trees[commit.folder] = commit.name
        tip = write_commit(write_tree(trees, cleaned), [tip, *ITS_BRANCH.findall(message)], message, commit.time)
    git('update-ref', 'refs/heads/main', tip)
    INDEX.unlink(missing_ok=True)

    check()
    print(f'{len(commits) + 1} commits, up to {tip[:8]} -> {OUT}')


if __name__ == '__main__':
    main()
