"""Whether a driver passes on to the chip what it was asked: for draws whose settings change in every way that Vulkan allows,
what dev/driver_states.cpp asked is compared with what the driver wrote for the chip (dev/fake_mali.cpp, FAKE_COMMANDS).
A driver that forgets a setting, or takes that of another pipeline, shows here without anything being drawn.

usage: python dev/driver_states.py <folder of a driver> <chip> [--seeds <count>] [--draws <count>] 
                                    [--with STATES_...=1 ...] [settings that may change]
  --with   STATES_AGAIN, STATES_MASK, STATES_GROUPS, STATES_ALL or STATES_WHOLE: see dev/driver_states.cpp
Only for Mali chips of the Valhall kind that get their work in jobs (G57, G68, G77 and G78).
"""
import argparse
import collections
import re
import sys

import bare_game
import fake_mali
import makers_driver
from device import BUILD, adb, shell
from common import ANDROID_TARGET, CLANGXX, PORT, run

PROGRAM = BUILD / 'driver_states'
FOLDER = bare_game.FOLDER
VK_COMPARE = ['never', 'less', 'equal', 'lequal', 'greater', 'notequal', 'gequal', 'always']  # (the chip's have the same order)
VK_OPERATION = ['keep', 'zero', 'replace', 'incr', 'decr', 'invert', 'incrwrap', 'decrwrap']
CHIP_OPERATION = ['keep', 'replace', 'zero', 'invert', 'incrwrap', 'decrwrap', 'incr', 'decr']


def passes(compare, new, old):
    return {'never': False, 'less': new < old, 'equal': new == old, 'lequal': new <= old, 'greater': new > old,
            'notequal': new != old, 'gequal': new >= old, 'always': True}[compare]


def operate(operation, old, reference):
    return {'keep': old, 'zero': 0, 'replace': reference, 'incr': min(old + 1, 255), 'decr': max(old - 1, 0),
            'invert': old ^ 255, 'incrwrap': (old + 1) & 255, 'decrwrap': (old - 1) & 255}[operation]


# Settings can be written in several ways that come to the same, so what counts is what they do: to a stencil value, and to a
# point that is nearer than, as far as or farther than what is there.
def effect(state):
    done = []
    for old in (0, 1, 0x0f, 0x7f, 0x80, 0xfe, 0xff):
        for depth in (-1, 0, 1):
            is_near = not state['depth_test'] or passes(state['depth_compare'], depth, 0)
            stencil, is_drawn = old, is_near
            if state['stencil_test']:
                read, write, reference = state['read_mask'], state['write_mask'], state['reference']
                is_in = passes(state['stencil_compare'], reference & read, old & read)
                operation = state['fail'] if not is_in else state['pass'] if is_near else state['depth_fail']
                stencil = old & ~write | operate(operation, old, reference) & write
                is_drawn = is_in and is_near
            done.append((is_drawn, stencil, is_drawn and state['depth_test'] and state['depth_write'] and depth != 0))
    return done


def asked(line):
    value = {name: int(number, 16) for name, number in re.findall(r'(\w+)=(0x[0-9a-f]+|0)', line)}
    operation = value['stencilop']
    return dict(cull=value['cull'], front=value['front'], depth_test=value['depthtest'], depth_write=value['depthwrite'],
                depth_compare=VK_COMPARE[value['depthcompare']], stencil_test=value['stenciltest'],
                stencil_compare=VK_COMPARE[operation & 15], fail=VK_OPERATION[operation >> 4 & 15],
                depth_fail=VK_OPERATION[operation >> 8 & 15], **{'pass': VK_OPERATION[operation >> 12 & 15]},
                read_mask=value['readmask'], write_mask=value['writemask'], reference=value['reference'], bias=value['bias'])


def told(draw, depth):
    """What the chip reads: the places are those of Mesa's src/panfrost/genxml/v9.xml."""
    import struct
    flags = draw[32]
    as_float = lambda word: struct.unpack('<f', struct.pack('<I', word))[0]
    return dict(cull=flags >> 17 & 3, front=1 - (flags >> 16 & 1), depth_test=1, depth_write=depth[4] >> 27 & 1,
                depth_compare=VK_COMPARE[depth[4] >> 29 & 7], stencil_test=depth[0] >> 31 & 1,
                stencil_compare=VK_COMPARE[depth[0] >> 4 & 7], fail=CHIP_OPERATION[depth[0] >> 7 & 7],
                depth_fail=CHIP_OPERATION[depth[0] >> 10 & 7], **{'pass': CHIP_OPERATION[depth[0] >> 13 & 7]},
                read_mask=depth[1] >> 16 & 255, write_mask=depth[1] & 255, reference=depth[2] & 255,
                bias=as_float(depth[6]) if depth[4] >> 28 & 1 else 0)


def differences(want, got):
    """The names of what the chip would do otherwise."""
    found = [name for name in ('cull', 'bias') if want[name] != got[name]]
    if want['cull'] and want['front'] != got['front']:
        found.append('front')
    wanted, given = effect(want), effect(got)
    if any(a[0] != b[0] for a, b in zip(wanted, given)):
        found.append('which points are drawn')
    if any(a[1] != b[1] for a, b in zip(wanted, given)):
        found.append('stencil')
    if any(a[2] != b[2] for a, b in zip(wanted, given)):
        found.append('depth')
    return found


def timing(draw, state):
    """When the chip tests a point and writes its depth and stencil: before the program ran, or after. It only counts if there is
    something to write."""
    writes = any(stencil != old or depth for (_, stencil, depth), old in
                 zip(effect(state), [old for old in (0, 1, 0x0f, 0x7f, 0x80, 0xfe, 0xff) for _ in range(3)]))
    return dict(test=draw[32] >> 2 & 3, write=draw[32] >> 4 & 3, changes_coverage=draw[32] >> 20 & 1) if writes else {}


def judge(log, half):
    draws, last = {}, None
    for line in log.splitlines():
        if line.startswith('DRAW '):
            last = [int(word, 16) for word in line.split()[1:]]
        elif line.startswith('DEPTH ') and last:
            draws[(last[27] & 0xffff) + 1] = last, [int(word, 16) for word in line.split()[1:]]
    count, wrong = 0, []
    for number, line in re.findall(r'^WANT (\d+) (.*)', log, re.M):
        if int(number) in draws:
            count += 1
            want, got = asked(line), told(*draws[int(number)])
            names = differences(want, got)
            if int(number) + half in draws:
                plain = draws[int(number) + half]
                want['when'], got['when'] = timing(plain[0], want), timing(draws[int(number)][0], want)
                names += ['when it is written'] if want['when'] != got['when'] else []
                names += ['even in the plainest way'] if differences(want, told(*plain)) else []
            if names:
                wrong.append((int(number), names, want, got))
    return count, wrong


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('driver')
    parser.add_argument('chip')
    parser.add_argument('--seeds', type=int, default=8)
    parser.add_argument('--draws', type=int, default=250)
    parser.add_argument('--with', dest='more', action='append', default=[])
    parser.add_argument('settings', nargs='*')
    arguments = parser.parse_intermixed_args()
    if arguments.draws > 500:
        sys.exit('no more than 500 draws: each has a width of its own, twice')
    built = run(CLANGXX, ANDROID_TARGET, '-std=c++20', '-O1', '-static-libstdc++', PORT / 'dev/driver_states.cpp', '-o', PROGRAM)
    if built.returncode:
        sys.exit(built.stderr)
    before = fake_mali.prepare(arguments.driver)
    adb('push', PROGRAM, f'{FOLDER}/driver_states')
    number, cores = fake_mali.CHIPS[arguments.chip]
    draws, wrong, kinds = 0, 0, collections.Counter()
    (BUILD / 'states').mkdir(exist_ok=True)
    for seed in range(1, arguments.seeds + 1):
        log = shell(f'cd {FOLDER} && chmod 755 driver_states && env {makers_driver.SIMPLER} SASRT_CHIP={before} FAKE_COMMANDS=1 '
                    f'{" ".join(arguments.more)} '
                    f'FAKE_CHIP={number:#x} FAKE_CORES={cores:#x} timeout -s KILL 30 ./driver_states {FOLDER}/driver.so {seed} '
                    f'{arguments.draws} {" ".join(arguments.settings)} 2>&1; true')
        (BUILD / f'states/{seed}.log').write_text(log, encoding='utf-8')
        if seed == 1:
            print('\n'.join(re.findall(r'^(?:CHIP|MAY CHANGE|FAILED).*', log, re.M)) or log[-600:])
        count, found = judge(log, arguments.draws)
        draws, wrong = draws + count, wrong + len(found)
        kinds.update(name for _, names, _, _ in found for name in names)
        for draw, names, want, got in found[:1]:
            print(f'  seed {seed} draw {draw}: {", ".join(names)}')
            print('     asked', {name: value for name, value in want.items() if value != got[name]})
            print('     told ', {name: value for name, value in got.items() if value != want[name]})
    print(f'{draws} of {arguments.seeds * arguments.draws} draws found, {wrong} wrong', dict(kinds))
    bare_game.tidy()


if __name__ == '__main__':
    main()
