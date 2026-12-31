"""Makes the connected device pass for the phones of players: with their chip's name and driver, so that the game takes the
same ways, and without what they lack (SASRT_PHONE: host/justvk/vulkan/phone.cpp, and imitatePhone in
third_party/dxvk/src/dxvk/dxvk_device_info.cpp). The picture is real, but comes from this device's own driver: faults of theirs need SASRT_FAULT.

usage: python dev/android/phones.py make <run.log or report.json> [...]
                                                    writes phones/<chip>.txt for each chip in players' logs, or in
                                                    reports of vulkan.gpuinfo.org
       python dev/android/phones.py test [name ...]         the chip test on each of them, without the app
       python dev/android/phones.py race [name ...]         and two moments of a race, held against this device as it is
PHONES names another folder with phones.
"""
import json
import os
import pathlib
import re
import sys

import bare_game
from device import BUILD, run, ADB, SERIAL
from parity import compare, read_picture

PHONES = pathlib.Path(os.environ.get('PHONES') or pathlib.Path(__file__).parent / 'phones')
FOLDER = bare_game.FOLDER
START = 2  # updates since the race began: here it is the same each time to the pixel
MOMENTS = (START, 60, 180)  # and until about 200 roughly so, as host/app/picture_check.cpp looks at it
RACE = (f'SART_AUTORACE=2,1 SART_AUTOHUD=1 SART_SEED=5 SART_SKIPINTRO=1 SART_TOUCHMODE=mobile {bare_game.HIGH} '
        f'SASRT_DIRECT=0 SART_PARITY={",".join(map(str, MOMENTS))} SART_PARITY_WAYS=0 SART_PARITY_SETTLE=20')
SEEN = 16  # of 255
MOST = .04  # of the picture: the snow, the engines' glow and the turning place number are never the same
SQUARES = (12, 9)
OTHER, MOST_SQUARES = 24, .1
# VkDriverId, the chip maker's number, and what the maker's own first number of a version is
MAKERS = {'Adreno': (8, 0x5143, 512), 'Mali': (9, 0x13b5, 0), 'Xclipse': (21, 0x144d, 0), 'PowerVR': (7, 0x1010, 0)}

LIMITS = ('maxImageDimension2D', 'maxImageDimension3D')  # for JustVK (host/justvk/vulkan/phone.cpp)

# What they can't do with small numbers and rounding: a log doesn't tell, all reports of a maker say the same
PRESERVE_16, FLUSH_16 = 'shaderDenormPreserveFloat16', 'shaderDenormFlushToZeroFloat16'
FLUSH_32, ROUND_16, ROUND_32 = 'shaderDenormFlushToZeroFloat32', 'shaderRoundingModeRTEFloat16', 'shaderRoundingModeRTEFloat32'


def lacking_ways(name, version):
    if 'Adreno' in name:
        return {FLUSH_16} if version >> 12 & 0x3ff >= 800 else {PRESERVE_16}
    return {FLUSH_16, FLUSH_32, ROUND_16, ROUND_32} if 'PowerVR' in name else set()


def read_phones(text):
    """(name, version, {extensions}, {features that are off}) for each start in a log that got that far."""
    for start in re.split(r'(?=^.*options: )', text, flags=re.M):
        device = re.search(r'Found device: (.*?) \((.*)\)', start)
        extensions = re.search(r'Enabled extensions:\n((?:info:    \S+\n)+)', start)
        if not device or not extensions:
            continue
        features = start[extensions.end():]
        features = features[:re.search(r'^(?!info:  )', features, flags=re.M).start()]
        off = {name for name, value in re.findall(r'^info:    (\w+) +: (\d)$', features, flags=re.M) if value == '0'}
        name = start[device.start(1):start.index('\n', device.start(1))]
        name, version = re.match(r'(.*) \(.*?([\d.]+)\)$', name).groups()
        yield name, version, set(extensions[1].replace('info:', '').split()), off


def write_phone(name, version_text, version, driver, vendor, extensions, off, more=()):
    lines = [f'name {name}', f'vendor {vendor:#x}', f'driver {driver}', f'version {version}', *more]
    lines += [f'has {extension}' for extension in sorted(extensions)] + [f'lacks {feature}' for feature in sorted(off | lacking_ways(name, version))]
    short = re.sub(r'[^\w-]+', '-', name.replace('(TM) ', '').replace('Samsung ', '')).strip('-')
    text = '\n'.join(lines) + '\n'
    number = 1
    while True:  # (the same driver can have other things on another phone)
        path = PHONES / f'{short}-{version_text}{f"-{number}" if number > 1 else ""}.txt'
        if not path.exists() or path.read_text(encoding='utf-8') == text:
            break
        number += 1
    path.write_text(text, encoding='utf-8', newline='\n')


def make_from_log(log):
    for name, version, extensions, off in read_phones(pathlib.Path(log).read_text(encoding='utf-8', errors='replace')):
        driver, vendor, first = next(value for maker, value in MAKERS.items() if maker in name)
        major, minor, patch = (int(part) for part in version.split('.'))
        number = (first or major) << 22 | minor << 12 | patch
        write_phone(name, version, number, driver, vendor, extensions, off, ['pushdata 128'] if 'Xclipse 53' in name else [])


def from_report(report):
    """What a report says, as write_phone takes it."""
    properties = report['properties']
    features = dict(report['features'])
    for core in ('core11', 'core12', 'core13'):
        features.update((report.get(core) or {}).get('features') or {})
    for one in (report.get('extended') or {}).get('devicefeatures2') or []:
        features.setdefault(one['name'], one['supported'])
    off = {name for name, value in features.items() if str(value).lower() in ('0', 'false')}
    formats = [f'format {number} {int(of["linearTilingFeatures"]):x} {int(of["optimalTilingFeatures"]):x} {int(of["bufferFeatures"]):x}'
               for number, of in report['formats'] if number < 1000 and (of['optimalTilingFeatures'] or of['bufferFeatures'])]
    driver = ((report.get('core12') or {}).get('properties') or {}).get('driverID')
    return dict(name=properties['deviceName'], version_text=properties['driverVersionText'], version=properties['driverVersion'],
                driver=int(driver or next((value[0] for maker, value in MAKERS.items() if maker in properties['deviceName']), 0)),
                vendor=properties['vendorID'], extensions={one['extensionName'] for one in report['extensions']}, off=off,
                more=[f'pushdata {properties["limits"]["maxPushConstantsSize"]}', f'api {properties["apiVersion"]}',
                      *(f'limit {name} {properties["limits"][name]}' for name in LIMITS), *formats])


def make(files):
    PHONES.mkdir(exist_ok=True)
    for path in files:
        if path.endswith('.json'):
            write_phone(**from_report(json.loads(pathlib.Path(path).read_text(encoding='utf-8'))))
        else:
            make_from_log(path)
    print('\n'.join(path.stem for path in sorted(PHONES.glob('*.txt'))))


def judge_test(log):
    result = dict(re.findall(r'^(\w+)=(-?\d+)$', log, flags=re.M))
    bad = [f'{name}={count}' for name, count in result.items() if count != '0']
    return bad if log.rstrip().endswith('done') else [*bad, 'the chip test did not end']


def fetch(name):
    folder = BUILD / 'phones' / name
    folder.mkdir(parents=True, exist_ok=True)
    for moment in MOMENTS:
        (folder / f'{moment}.bmp').unlink(missing_ok=True)
        run(ADB, '-s', SERIAL, 'pull', f'{FOLDER}/game/parity/{moment}_0/frame_000.bmp', folder / f'{moment}.bmp')
    return folder


def roughly(path):
    """The mean colours of a few squares."""
    picture = read_picture(path)
    across, down = SQUARES
    height, width = (picture.shape[0] // down) * down, (picture.shape[1] // across) * across
    return picture[:height, :width].reshape(down, height // down, across, width // across, 3).mean(axis=(1, 3))


def judge_race(name):
    own, usual = fetch(name), BUILD / 'phones/own'
    bad = []
    for moment in MOMENTS:
        picture = own / f'{moment}.bmp'
        if not picture.exists():
            bad.append(f'no picture at {moment}')
            continue
        if moment == START:
            different, most = (compare(picture, usual / f'{moment}.bmp') > SEEN).mean(), MOST
        else:
            different, most = (abs(roughly(picture) - roughly(usual / f'{moment}.bmp')).max(axis=2) > OTHER).mean(), MOST_SQUARES
        print(f'    at {moment}: {100 * different:.2f}% differs')
        bad += [f'another picture at {moment}'] if different > most else []
    return bad


def main(races, names):
    phones = [path for path in sorted(PHONES.glob('*.txt')) if not names or any(name in path.stem for name in names)]
    bare_game.prepare(*phones)
    if races:
        bare_game.start(RACE, 70)
        fetch('own')
    wrong = 0
    for phone in phones:
        log = bare_game.start(f'SASRT_PHONE={FOLDER}/{phone.name} {RACE if races else ""}', 70 if races else 0)
        (BUILD / 'logs' / f'phone_{phone.stem}.log').write_text(log, encoding='utf-8')
        print(phone.stem, flush=True)
        bad = judge_race(phone.stem) if races else judge_test(log)
        bad += [line for line in log.splitlines() if re.search('Missing:|NOT AVAILABLE|Skipping:|CRASH|not compiled', line)]
        bad += [] if 'Imitating a phone' in log else ['it was not imitated']
        wrong += bool(bad)
        print(f'  {"WRONG: " + "  ".join(bad[:4]) if bad else "right"}', flush=True)
    bare_game.tidy()
    sys.exit(1 if wrong else 0)


if __name__ == '__main__':
    if sys.argv[1:2] == ['make']:
        make(sys.argv[2:])
    elif sys.argv[1:2] in (['test'], ['race']):
        main(sys.argv[1] == 'race', sys.argv[2:])
    else:
        sys.exit(__doc__)
