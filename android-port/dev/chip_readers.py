"""What the words mean that a driver gives a graphics chip for a draw (the line TOLD of the imitated chips), for each kind of chip.
Each reader gives the settings with the same names, for dev/driver_states.py:

  cull           which sides are left out: 1 the front, 2 the back
  front          which side is the front: 0 the one that goes counterclockwise, 1 clockwise, as in Vulkan
  depth_test, depth_write, depth_compare, stencil_test, stencil_compare, fail, depth_fail, pass, read_mask, write_mask, reference
  bias           by how much the depth of a slope is moved
  is_early       whether the chip writes depth and stencil before the program has run, which is wrong if that leaves points out

The places are those of Mesa's descriptions (src/panfrost/genxml, src/freedreno/registers, src/amd/registers and
src/imagination/csbgen), and where there is none they were found with dev/find_settings.py.
"""
import struct

COMPARE = ['never', 'less', 'equal', 'lequal', 'greater', 'notequal', 'gequal', 'always']  # (the same order everywhere)
MALI_LATE = 3  # (Pixel Kill: Force Late)
MALI_OPERATION = ['keep', 'replace', 'zero', 'invert', 'incrwrap', 'decrwrap', 'incr', 'decr']


def as_float(word):
    return struct.unpack('<f', struct.pack('<I', word))[0]


def valhall(words):
    """A Mali since the G57: its flags, and the 8 words of depth and stencil (v9.xml, v10.xml: DCD Flags 0, Depth/stencil)."""
    flags, depth = words[0], words[1:]
    return {'cull': flags >> 17 & 3, 'front': 1 - (flags >> 16 & 1), 'depth_test': 1, 'depth_write': depth[4] >> 27 & 1,
            'depth_compare': COMPARE[depth[4] >> 29 & 7], 'stencil_test': depth[0] >> 31 & 1,
            'stencil_compare': COMPARE[depth[0] >> 4 & 7], 'fail': MALI_OPERATION[depth[0] >> 7 & 7],
            'depth_fail': MALI_OPERATION[depth[0] >> 10 & 7], 'pass': MALI_OPERATION[depth[0] >> 13 & 7],
            'read_mask': depth[1] >> 16 & 255, 'write_mask': depth[1] & 255, 'reference': depth[2] & 255,
            'bias': as_float(depth[6]) if depth[4] >> 28 & 1 else 0,
            'is_early': (flags >> 4 & 3) != MALI_LATE}


def bifrost(words):
    """A Mali before the G57: the first word of the draw, and the 16 of its renderer's state (v6.xml, v7.xml)."""
    flags, state = words[0], words[1:]
    front = state[10]
    return {'cull': flags >> 6 & 3, 'front': 1 - (flags >> 5 & 1), 'depth_test': 1, 'depth_write': state[8] >> 27 & 1,
            'depth_compare': COMPARE[state[8] >> 24 & 7], 'stencil_test': state[9] >> 16 & 1,
            'stencil_compare': COMPARE[front >> 16 & 7], 'fail': MALI_OPERATION[front >> 19 & 7],
            'depth_fail': MALI_OPERATION[front >> 22 & 7], 'pass': MALI_OPERATION[front >> 25 & 7],
            'read_mask': front >> 8 & 255, 'write_mask': state[9] & 255, 'reference': front & 255,
            'bias': as_float(state[6]) if state[9] >> 28 & 1 else 0,
            'is_early': (state[4] >> 23 & 3) != MALI_LATE}


AMD_OPERATION = ['keep', 'zero', 'ones', 'replace', 'replace', 'incr', 'decr', 'invert', 'incrwrap', 'decrwrap']


def xclipse(words):
    """AMD's registers DB_DEPTH_CONTROL, DB_STENCIL_CONTROL, DB_STENCILREFMASK, PA_SU_SC_MODE_CNTL, PA_SU_POLY_OFFSET_FRONT_SCALE and
    DB_SHADER_CONTROL (src/amd/registers)."""
    depth, stencil, numbers, sides, slope, when = words
    operation = lambda place: AMD_OPERATION[stencil >> place & 15] if (stencil >> place & 15) < 10 else 'unknown'
    return {'cull': sides & 3, 'front': sides >> 2 & 1, 'depth_test': depth >> 1 & 1, 'depth_write': depth >> 2 & 1,
            'depth_compare': COMPARE[depth >> 4 & 7], 'stencil_test': depth & 1, 'stencil_compare': COMPARE[depth >> 8 & 7],
            'fail': operation(0), 'pass': operation(4), 'depth_fail': operation(8), 'read_mask': numbers >> 8 & 255,
            'write_mask': numbers >> 16 & 255, 'reference': numbers & 255,
            'bias': as_float(slope) / 16 if sides >> 11 & 1 else 0, 'is_early': not when >> 6 & 1}  # (whether points can be left out)


ADRENO_OPERATION = ['keep', 'zero', 'replace', 'incr', 'decr', 'invert', 'incrwrap', 'decrwrap']


def adreno(words):
    """An Adreno since the 6xx: RB_DEPTH_CNTL, RB_STENCIL_CNTL, RB_STENCIL_REF_CNTL, RB_STENCIL_MASK, RB_STENCIL_WRITE_MASK, GRAS_SU_CNTL,
    GRAS_SU_POLY_OFFSET_SCALE and RB_DEPTH_PLANE_CNTL (a6xx.xml)."""
    depth, stencil, reference, read_mask, write_mask, sides, slope, when = words
    return {'cull': sides & 3, 'front': sides >> 2 & 1, 'depth_test': depth & 1, 'depth_write': depth >> 1 & 1,
            'depth_compare': COMPARE[depth >> 2 & 7], 'stencil_test': stencil & 1, 'stencil_compare': COMPARE[stencil >> 8 & 7],
            'fail': ADRENO_OPERATION[stencil >> 11 & 7], 'pass': ADRENO_OPERATION[stencil >> 14 & 7],
            'depth_fail': ADRENO_OPERATION[stencil >> 17 & 7], 'read_mask': read_mask & 255, 'write_mask': write_mask & 255,
            'reference': reference & 255, 'bias': as_float(slope) if sides >> 11 & 1 else 0, 'is_early': when & 3 == 0}


def adreno5(words):
    """An Adreno 5xx, which has the numbers for stencil in one register: RB_STENCILREFMASK (a5xx.xml)."""
    depth, stencil, numbers, sides, slope, when = words
    return adreno([depth, stencil, numbers, numbers >> 8, numbers >> 16, sides, slope, when])


POWERVR_PUNCH_THROUGH = 2  # (the first of the kinds of draw that can leave points out)
POWERVR_OPERATION = ['keep', 'zero', 'replace', 'incr', 'decr', 'invert', 'incrwrap', 'decrwrap']


def powervr(words):
    """A BXM-8-256: the settings that dev/fake_powervr_orders.h gathers, STATE_ISPCTL, STATE_ISPA, STATE_ISPB and STATE_PPP_CTRL
    (rogue/ppp.xml), and the slope. Which side is the front isn't in that description, nor that the first two bits are the sides."""
    control, front, stencil, sides, slope = words[0], words[1], words[2], words[-2], words[-1]
    return {'cull': sides & 3, 'front': 1 - (sides >> 16 & 1), 'depth_test': 1, 'depth_write': 1 - (front >> 21 & 1),
            'depth_compare': COMPARE[front >> 17 & 7], 'stencil_test': control >> 18 & 1, 'stencil_compare': COMPARE[stencil >> 25 & 7],
            'fail': POWERVR_OPERATION[stencil >> 22 & 7], 'depth_fail': POWERVR_OPERATION[stencil >> 19 & 7],
            'pass': POWERVR_OPERATION[stencil >> 16 & 7], 'read_mask': stencil >> 8 & 255, 'write_mask': stencil & 255,
            'reference': front & 255, 'bias': as_float(slope) if control >> 17 & 1 else 0,
            'is_early': (front >> 24 & 7) < POWERVR_PUNCH_THROUGH}


READERS = {'powervr': powervr, 'adreno': adreno, 'adreno5': adreno5, 'xclipse': xclipse, 'valhall': valhall, 'bifrost': bifrost}
