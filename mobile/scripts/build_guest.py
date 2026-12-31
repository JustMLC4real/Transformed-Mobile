"""Compiles the game's own source (Re-Transformed) for 64-bit Android, or for iOS (SASRT_PLATFORM, common.py).

usage: python scripts/build_guest.py [filter] [-v] [-a]
  filter   a regular expression: only the files whose path matches it
  -v       names the files that failed
  -a       all files, also those of which nothing changed since they were compiled (headers count too)
"""
import collections
import concurrent.futures
import pathlib
import re
import sys
import time
import xml.etree.ElementTree as ElementTree

import program_tables
from common import (BUILD, CLANGXX, IS_IOS, IS_SIMULATOR, PORT, RE_TRANSFORMED, TARGET, WORKERS, include, run,
                    write_if_changed)
from hold_constructors import hold_constructors

RECON = RE_TRANSFORMED / 'recon'
OUT = BUILD / 'guest'
# A long has 32 bits on Windows and 64 here: the game's source may have none, except in comments and texts.
NOT_CODE = re.compile(rb'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', re.S)
LONG = re.compile(rb'\blong\b(?!\s+(long|double)\b)(?<!long long)')
FLAGS_USED = OUT / 'flags.txt'  # after a change in it everything is compiled again
PROJECT_NAMESPACE = '{http://schemas.microsoft.com/developer/msbuild/2003}'

# Diagnostics for Windows, XAudio2 and the x86 video decoder: replaced in guest/src or left out.
LEFT_OUT = re.compile(r'SlRenderProbe\.cpp|SlCallStack\.cpp|CriSmpMvSoundPc|/dct/|m2vamc|m2vaprd|'
                      r'SlDisplayVrr\.cpp|SlFrameLatency\.cpp')
WITH_EXCEPTIONS = '/DataConvert/'  # the one part of the game that uses them

HEADERS = include(PORT / 'guest/include', BUILD / 'gen', RECON, RECON / 'ATG/SumoLibraries/Sdk', RECON / 'ATG/SumoEngine/Sdk')
SYSTEM_HEADERS = include(PORT / 'third_party/dxvk/include/native/directx', option='-isystem')
FLAGS = [
    TARGET, '-fPIC', '-fvisibility=hidden', '-ffunction-sections', '-fdata-sections',
    '-std=c++17', '-O2', '-g0', '-DNDEBUG',
    # as Microsoft's compiler does it
    '-fsigned-char', '-fms-extensions', '-fms-volatile', '-fshort-wchar', '-fdelayed-template-parsing', '-fno-exceptions',
    '-fno-strict-aliasing', '-fno-threadsafe-statics', '-fno-sized-deallocation', '-fwrapv', '-ffp-contract=off', '-frtti',
    '-Xclang', '-mno-constructor-aliases',  # each class has its own destructors, for inline_bodies.cpp
    '-DNO_GZIP',
    '-Wno-everything', '-ferror-limit=0',
    # but not a pointer that loses half of itself
    '-Werror=pointer-to-int-cast', '-Werror=int-to-pointer-cast',
    '-include', str(PORT / 'guest/include/guest_prefix.h'),
    '-include', str(RECON / 'ATG/SumoLibraries/Sdk/SlCore/Common/SlCompat.h'),
]
if IS_IOS:
    FLAGS += ['-D_FORTIFY_SOURCE=0']  # else Apple's headers call its own printf and strcpy in place of the game's
if IS_SIMULATOR:
    # An Intel Mac's: the vector instructions of ARM are played by SIMDe, and the game's stand-ins for those of x86 must
    # not be taken for the compiler's own.
    SIMDE = PORT.parent / 'x86-bouw'
    FLAGS += ['-msse4.2', '-D_mm_pause=port_mm_pause', '-D__rdtsc=port_rdtsc', *include(SIMDE / 'x86shim', SIMDE)]

# In this order the projects are linked, and so their constructors run. It is what the build on Windows came to by itself.
PROJECT_ORDER = """
    WeaponPodManager Water TriggerPhantom SumoPlatform SumoNet SumoAvatar StatManager StatData SeSumoTool Race Navigation
    Movie MemoryCard DataConvert ASN_App cri_base cri_movie SlUtils SlSkeleton SlSimpleMemoryLayer SlSceneManager
    SlRuntimePrim SlResourceDatabase SlRender SlPhysics SlParticle SlModel SlMemory SlMaths SlInput SlGI SlFile
    SlDecompress SlCore SlAudio_Wwise SlAnimation SeWorkspace SeUtils SeSceneGraph SeResource SeRender SePostFx SePhysics
    SeParticle SeInput SeGI SeCore SeAudio_Wwise SeAnimation""".split()


def projects():
    """Re-Transformed's Visual Studio projects, in PROJECT_ORDER; one that isn't in it comes last."""
    order = {f'{name}_PcDx9_10': number for number, name in enumerate(PROJECT_ORDER)}
    return sorted(RECON.rglob('*.vcxproj'), key=lambda path: (order.get(path.stem, len(order)), path.as_posix()))


def own_sources():
    """Those of the port itself: the ones in no folder first."""
    folder = PORT / 'guest/src'
    return sorted(folder.rglob('*.cpp'), key=lambda path: (path.parent != folder, path.as_posix()))


def sources():
    """The files that Re-Transformed's Visual Studio projects have for 64 bits, and those of the port itself."""
    found = {}
    for project in projects():
        if 'dxvk' in project.name.lower() or 'zlib' in str(project).lower():
            continue
        for entry in ElementTree.parse(project).iter(PROJECT_NAMESPACE + 'ClCompile'):
            name = (entry.get('Include') or '').replace('$(SartRecon)', str(RECON) + '/')
            only_32_bits = "!='x64'" in (entry.get('Condition') or '')
            if not name or '$(' in name or '*' in name or only_32_bits:
                continue
            path = pathlib.Path(project.parent / name.replace('\\', '/')).resolve()
            if path.exists() and not LEFT_OUT.search(path.as_posix()):
                found[path] = True
    for path in own_sources():
        found[path] = True
    return list(found)


def longs():
    """The places in the game's source where a long is left."""
    folders = (RECON / 'ATG', RECON / 'Game', RECON / 'Libraries', RECON / 'Tools', PORT / 'guest')
    files = [path for folder in folders for path in folder.rglob('*') if path.suffix in ('.h', '.inl', '.cpp')]
    found = []
    for path in files:
        data = path.read_bytes()
        if b'long' in data and not LEFT_OUT.search(path.as_posix()):
            code = NOT_CODE.sub(lambda match: b'\n' * match.group().count(b'\n'), data)
            found += [f'{path.name}:{code.count(chr(10).encode(), 0, match.start()) + 1}' for match in LONG.finditer(code)]
    return found


def relative_name(source):
    return source.relative_to(PORT.parent if PORT in source.parents else RE_TRANSFORMED)


def object_file(source):
    return OUT / relative_name(source).with_suffix('.o')


def changed_at(path, known={}):
    """When a file was last changed (each is looked at once); one that is gone counts as changed."""
    if path not in known:
        try:
            known[path] = pathlib.Path(path).stat().st_mtime
        except OSError:
            known[path] = float('inf')
    return known[path]


def is_up_to_date(target):
    """Whether nothing that the object was made of, as the compiler listed it, is newer."""
    listed = target.with_suffix('.d')
    if not target.exists() or not listed.exists():
        return False
    made = target.stat().st_mtime
    names = listed.read_text(errors='replace').split(': ', 1)[1].replace('\\\n', ' ').replace('\\ ', '\0').split()
    return all(changed_at(name.replace('\0', ' ')) < made for name in [*names, str(FLAGS_USED)])


def compile_one(source):
    """Returns the file's name and what the compiler had against it (None: nothing)."""
    name = relative_name(source).as_posix()
    target = object_file(source)
    if '-a' not in sys.argv and is_up_to_date(target):
        return name, None
    target.parent.mkdir(parents=True, exist_ok=True)
    exceptions = ['-fexceptions'] if WITH_EXCEPTIONS in source.as_posix() else []
    result = run(CLANGXX, *FLAGS, *exceptions, *HEADERS, *SYSTEM_HEADERS, '-MD', '-c', source, '-o', target, encoding='utf-8')
    if result.returncode == 0:
        if IS_IOS:
            hold_constructors(target)
        return name, None
    target.unlink(missing_ok=True)
    return name, result.stderr


def summary(failed):
    """The errors, the most common first, each with the first place it was met."""
    counts, places = collections.Counter(), {}
    for text in failed.values():
        in_this_file = {}
        for path, line, message in re.findall(r'^(.*?):(\d+):\d+: (?:fatal )?error: (.*)$', text, re.M):
            in_this_file.setdefault(message, f'{pathlib.Path(path).name}:{line}')
        counts.update(in_this_file.keys())
        for message, place in in_this_file.items():
            places.setdefault(message, place)
    return [f'{count:5} {message[:170]}   [{places[message]}]' for message, count in counts.most_common(45)]


def main():
    filters = [argument for argument in sys.argv[1:] if not argument.startswith('-')]
    name_filter = filters[0] if filters else ''
    jobs = [source for source in sources() if re.search(name_filter, source.as_posix())]

    if found := longs():
        sys.exit('A long has 64 bits here, and 32 in the game: make it an int. ' + ' '.join(found[:40]))
    write_if_changed(FLAGS_USED, '\n'.join([*FLAGS, WITH_EXCEPTIONS]))
    program_tables.main()
    started = time.time()
    with concurrent.futures.ThreadPoolExecutor(WORKERS) as pool:
        failed = {name: errors for name, errors in pool.map(compile_one, jobs) if errors is not None}

    OUT.mkdir(parents=True, exist_ok=True)
    log = '\n'.join(f'##### {name}\n{errors}' for name, errors in failed.items())
    (OUT / 'errors.log').write_text(log, encoding='utf-8')
    print(f'{len(jobs) - len(failed)}/{len(jobs)} compiled, {len(failed)} failed, {time.time() - started:.0f}s')
    for line in summary(failed):
        print(line)
    if '-v' in sys.argv:
        print('\n'.join(list(failed)[:80]))


if __name__ == '__main__':
    main()
