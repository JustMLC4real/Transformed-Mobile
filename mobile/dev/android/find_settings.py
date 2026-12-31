"""Where a graphics chip keeps each setting, found without knowing anything of the chip: the registers whose bits agree with what
was asked, over many draws with all settings fixed. For writing a reader (chip_readers.py) of a chip that nobody has described.

usage: python dev/android/driver_states.py <driver> <chip> --seeds 1 --draws 400 --with FAKE_COMMANDS=2
       python dev/android/find_settings.py [log]
"""
import re
import sys

from device import BUILD
from driver_states import asked

# Of each setting: how many bits it has, and which test has to be on for it to count
SETTINGS = {'read_mask': (8, 'stencil_test'), 'write_mask': (8, 'stencil_test'), 'reference': (8, 'stencil_test'),
            'stencil_compare': (3, 'stencil_test'), 'fail': (3, 'stencil_test'), 'depth_fail': (3, 'stencil_test'),
            'pass': (3, 'stencil_test'), 'stencil_test': (1, None), 'depth_test': (1, None), 'depth_compare': (3, 'depth_test'),
            'depth_write': (1, 'depth_test'), 'cull': (2, None), 'front': (1, None), 'bias': (32, None)}


def meaning(uses, register, place, width):
    """What each value of the setting looks like there, or None if it isn't kept there."""
    looks = {}
    for value, registers in uses:
        bits = registers.get(register, 0) >> place & (1 << width) - 1
        if looks.setdefault(value, bits) != bits:
            return None
    return looks if len(set(looks.values())) == len(looks) > 1 else None


def main():
    log = open(sys.argv[1] if len(sys.argv) > 1 else BUILD / 'states/1.log', encoding='utf-8').read()
    wants = {int(number): asked(line) for number, line in re.findall(r'^WANT (\d+) (.*)', log, re.M)}
    half = max(wants)
    draws = []
    for width, line in re.findall(r'^REGISTERS (\d+) (.*)', log, re.M):
        if int(width) - half in wants:  # (the second half has all settings fixed)
            draws.append((wants[int(width) - half], {int(a): int(b) for a, b in re.findall(r'(\d+)=(\d+)', line)}))
    registers = sorted({register for _, held in draws for register in held})
    changing = [one for one in registers if len({held.get(one) for _, held in draws}) > 1]
    print(f'{len(draws)} draws, {len(changing)} of {len(registers)} registers change')
    for setting, (width, test) in SETTINGS.items():
        uses = [(want[setting], held) for want, held in draws if not test or want[test]]
        places = [(register, place, looks) for register in changing for place in range(33 - width)
                  if (looks := meaning(uses, register, place, width))]
        print(f'{setting}:', '; '.join(f'{register:#x} from bit {place} {looks}' for register, place, looks in places[:4]) or '-')


if __name__ == '__main__':
    main()
