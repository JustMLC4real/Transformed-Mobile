"""Whether a driver passes on to the chip what it was asked: for draws whose settings change in every way that Vulkan allows,
what dev/driver_states.cpp asked is compared with what the driver wrote for the chip (FAKE_COMMANDS of the imitated chips, which
dev/chip_readers.py reads).
A driver that forgets a setting, or takes that of another pipeline, shows here without anything being drawn.

usage: python dev/driver_states.py <folder of a driver> <chip> [--seeds <count>] [--draws <count>] 
                                    [--as justvk|dxvk] [--with STATES_...=1 ...] [settings that may change]
  --with   STATES_AGAIN, STATES_MASK, STATES_GROUPS, STATES_ALL or STATES_WHOLE: see dev/driver_states.cpp
  --reasons  how many lines to give of what goes wrong when
  --as     changes the settings in the manner of that renderer; without it in every manner that Vulkan allows
"""
import argparse
import collections
import re
import sys
import time

import bare_game
import chip_readers
import fake_adreno
import fake_mali
import fake_xclipse
from device import BUILD, adb, shell
from chip_readers import COMPARE
from common import ANDROID_TARGET, CLANGXX, PORT, run

# How our two renderers let settings change: dev/driver_states.cpp tells what the words mean
MANNERS = {'justvk': (['STATES_ALL=1', 'STATES_MASK=1'], ['readmask', 'writemask', 'reference', 'bias']),
           'dxvk': (['STATES_ALL=1', 'STATES_MASK=1', 'STATES_WHOLE=2'], [])}
PROGRAM = BUILD / 'driver_states'
FOLDER = bare_game.FOLDER
VK_OPERATION = ['keep', 'zero', 'replace', 'incr', 'decr', 'invert', 'incrwrap', 'decrwrap']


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


def writes(state):
    olds = [old for old in (0, 1, 0x0f, 0x7f, 0x80, 0xfe, 0xff) for _ in range(3)]
    return any(stencil != old or depth for (_, stencil, depth), old in zip(effect(state), olds))


def asked(line):
    value = {name: int(number, 16) for name, number in re.findall(r'(\w+)=(0x[0-9a-f]+|0)', line)}
    operation = value['stencilop']
    return dict(cull=value['cull'], front=value['front'], depth_test=value['depthtest'], depth_write=value['depthwrite'],
                depth_compare=COMPARE[value['depthcompare']], stencil_test=value['stenciltest'],
                stencil_compare=COMPARE[operation & 15], fail=VK_OPERATION[operation >> 4 & 15],
                depth_fail=VK_OPERATION[operation >> 8 & 15], **{'pass': VK_OPERATION[operation >> 12 & 15]},
                read_mask=value['readmask'], write_mask=value['writemask'], reference=value['reference'], bias=value['bias'])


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


# By which name driver_states.cpp calls what holds each setting
NAME_OF = {'cull': 'cull', 'front': 'front', 'depth_test': 'depthtest', 'depth_write': 'depthwrite', 'depth_compare': 'depthcompare',
           'stencil_test': 'stenciltest', 'stencil_compare': 'stencilop', 'fail': 'stencilop', 'depth_fail': 'stencilop',
           'pass': 'stencilop', 'read_mask': 'readmask', 'write_mask': 'writemask', 'reference': 'reference', 'bias': 'bias'}


def explain(log):
    """For each setting that the chip got wrong: whether it was set while drawing or fixed in the pipeline, whether there was
    another pipeline, and whose value it is instead."""
    told = {int(width): chip_readers.READERS[kind]([int(word, 16) for word in words.split()])
            for kind, width, words in re.findall(r'^TOLD (\w+) (\d+) (.*)', log, re.M)}
    pipelines = {int(number): asked(line) for number, line in re.findall(r'^PIPELINE (\d+) (.*)', log, re.M)}
    changes = {int(number): names.split() for number, names in re.findall(r'^CHANGES (\d+)(?: \(holes\))?(.*)', log, re.M)}
    others = {int(draw): int(number) for draw, number in re.findall(r'^BIND (\d+) (\d+)', log, re.M)}
    set_now = {(int(draw), name) for draw, name in re.findall(r'^SET (\d+) (\w+)=', log, re.M)}
    found, bound, before = collections.Counter(), None, None
    for number, line in re.findall(r'^WANT (\d+) (.*)', log, re.M):
        draw, want = int(number), asked(line)
        bound = others.get(draw, bound)
        got = told.get(draw)
        for key, name in NAME_OF.items() if got else ():
            is_idle = (key in ('depth_write', 'depth_compare') and not want['depth_test'] or
                       NAME_OF[key] in ('stencilop', 'readmask', 'writemask', 'reference') and not want['stencil_test'] or
                       key == 'front' and not want['cull'] or key == 'depth_test' and got['depth_compare'] == 'always')
            if is_idle or got[key] == want[key]:
                continue
            is_loose = name in changes[bound]
            whose = ("the pipeline's own" if is_loose and got[key] == pipelines[bound][key] else
                     "that of the draw before" if before and got[key] == before[key] else 'another')
            how = 'fixed' if not is_loose else 'set now' if (draw, name) in set_now else 'set before'
            found[key, how, 'another pipeline' if draw in others else 'the same pipeline', 'gets ' + whose] += 1
        before = want
    return found


def judge(log, half):
    draws = {}
    for kind, width, words in re.findall(r'^TOLD (\w+) (\d+) (.*)', log, re.M):
        draws[int(width)] = chip_readers.READERS[kind]([int(word, 16) for word in words.split()])
    count, wrong = 0, []
    for number, line in re.findall(r'^WANT (\d+) (.*)', log, re.M):
        if int(number) not in draws:
            continue
        count += 1
        want, got = asked(line), dict(draws[int(number)])
        is_early = got.pop('is_early')
        names = differences(want, got)
        if int(number) + half in draws:
            plain = dict(draws[int(number) + half])
            # In the plainest way the driver knows all, so if it is late there, it has to be. Later than needed is only slower.
            if writes(want) and is_early and not plain.pop('is_early'):
                names.append('written too early')
                want['is_early'], got['is_early'] = False, True
            names += ['even in the plainest way'] if differences(want, plain) else []
        if names:
            wrong.append((int(number), names, want, got))
    return count, wrong


def build():
    source = PORT / 'dev/driver_states.cpp'
    if not PROGRAM.exists() or PROGRAM.stat().st_mtime < source.stat().st_mtime:
        built = run(CLANGXX, ANDROID_TARGET, '-std=c++20', '-O1', '-static-libstdc++', source, '-o', PROGRAM)
        if built.returncode:
            sys.exit(built.stderr)


def maker_of(chip):
    return next(maker for maker in (fake_mali, fake_adreno, fake_xclipse) if chip in maker.CHIPS)


def prepare(driver, chip):
    build()
    before = maker_of(chip).prepare(driver)
    adb('push', PROGRAM, f'{FOLDER}/driver_states')
    return before


def ask(chip, before, seed, draws, manner=None, more=(), settings=()):
    """What the program and the imitated chip tell, for one series of draws."""
    usual, names = MANNERS.get(manner, ([], []))
    command = (f'cd {FOLDER} && chmod 755 driver_states && env {maker_of(chip).environment(chip, before)} FAKE_COMMANDS=1 '
               f'{" ".join([*usual, *more])} timeout -s KILL 30 ./driver_states {FOLDER}/driver.so {seed} {draws} '
               f'{" ".join(settings or names)} 2>&1; true')
    log = shell(command)
    for _ in range(3):
        if 'daemon' not in log:  # (the connection with the device is lost now and then)
            break
        time.sleep(2)
        log = shell(command)
    (BUILD / 'states').mkdir(exist_ok=True)
    (BUILD / f'states/{chip}-{manner or "any"}-{seed}.log').write_text(log, encoding='utf-8')
    return log


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('driver')
    parser.add_argument('chip')
    parser.add_argument('--seeds', type=int, default=8)
    parser.add_argument('--draws', type=int, default=250)
    parser.add_argument('--with', dest='more', action='append', default=[])
    parser.add_argument('--reasons', type=int, default=0)
    parser.add_argument('--as', dest='manner', choices=MANNERS)
    parser.add_argument('settings', nargs='*')
    arguments = parser.parse_intermixed_args()
    if arguments.draws > 500:
        sys.exit('no more than 500 draws: each has a width of its own, twice')
    before = prepare(arguments.driver, arguments.chip)
    draws, wrong, kinds, reasons = 0, 0, collections.Counter(), collections.Counter()
    for seed in range(1, arguments.seeds + 1):
        log = ask(arguments.chip, before, seed, arguments.draws, arguments.manner, arguments.more, arguments.settings)
        if seed == 1:
            print('\n'.join(re.findall(r'^(?:CHIP|MAY CHANGE|FAILED).*', log, re.M)) or log[-600:])
        count, found = judge(log, arguments.draws)
        draws, wrong = draws + count, wrong + len(found)
        reasons += explain(log) if found else collections.Counter()
        kinds.update(name for _, names, _, _ in found for name in names)
        for draw, names, want, got in found[:1]:
            print(f'  seed {seed} draw {draw}: {", ".join(names)}')
            print('     asked', {name: value for name, value in want.items() if value != got[name]})
            print('     told ', {name: value for name, value in got.items() if value != want[name]})
    print(f'{draws} of {arguments.seeds * arguments.draws} draws found, {wrong} wrong', dict(kinds))
    for reason, count in reasons.most_common(arguments.reasons):
        print(f'  {count:5} ' + ', '.join(reason))
    bare_game.tidy()


if __name__ == '__main__':
    main()
