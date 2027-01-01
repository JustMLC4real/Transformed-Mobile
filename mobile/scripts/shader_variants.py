"""Writes every variant the game can ask for of its own shaders to build/shaders, for make_shaders.py to compile.
Their sources are inside build/game.so, as texts.

A file is what the host sums up to find the shader again (host/d3d9/shaders.cpp): the entry point, the target, the macros
one a line, an empty line, and the source. Its name is that sum.

What is in build/shaders and belongs to none of them is removed.

usage: python scripts/shader_variants.py [-t]     (-t: also the variants that are only for measuring, SART_LIGHTWAYS)
"""
import itertools
import re
import sys

from common import BUILD

OUT = BUILD / 'shaders'
FNV_START, FNV_PRIME = 14695981039346656037, 1099511628211


def fnv64(data):
    value = FNV_START
    for byte in data:
        value = (value ^ byte) * FNV_PRIME & 0xFFFFFFFFFFFFFFFF
    return f'{value:016x}'


class Variants:
    def __init__(self):
        self.image = (BUILD / 'game.so').read_bytes()
        self.wanted = set()

    def source(self, start):
        """The whole text in the image that starts so."""
        assert self.image.count(start) == 1, start
        at = self.image.index(start)
        return self.image[at:self.image.index(b'\0', at)]

    def sources(self, pattern):
        return [match.group() for match in re.finditer(rb'(?<=\0)' + pattern, self.image)]

    def add(self, source, *macros, target='ps_3_0'):
        text = '\n'.join(['main', target, *macros, '', '']).encode() + source
        path = OUT / (fnv64(text) + '.hlsl')
        if not path.exists():
            print('new', path.stem, target, *macros)
        path.write_bytes(text)
        self.wanted.add(path.stem)


def add_all(variants, for_measuring):
    shadow = variants.source(b'float4 gSampleOffset : register(c7);\nfloat4 filterA[2]')
    for kind, packed, points in itertools.product('012', '01', '57'):
        variants.add(shadow, f'KIND={kind}', f'PACKED={packed}', f'POINTS={points}')
        if packed == '0' and points == '5':  # the port reads four texels at once there (SlSceneShortcut::kFourTexelsARead)
            variants.add(shadow, f'KIND={kind}', f'PACKED={packed}', f'POINTS={points}', 'FOUR=1')

    water = variants.source(b'sampler2D colour : register(s13);\nsampler2D depth : register(s14);')
    for kind in '0123456':
        variants.add(water, f'WATER={kind}')

    grading = variants.source(b'float4 grey : register(c37);')
    variants.add(grading)
    variants.add(grading, 'MOTION_BLUR=1')

    look = variants.source(b'sampler2D map0 : register(s13);\nsampler2D map1 : register(s14);\nsampler2D map2 : register(s15);\nstatic const')
    for number in range(9):  # (SlSceneLook.cpp)
        variants.add(look, f'PROGRAM={number}')

    light = variants.source(b'#ifndef TEST\n#define TEST 0')
    for volumes, broad, height, matte in itertools.product('01', '012345', '01', '01'):
        variants.add(light, f'VOLUMES={volumes}', f'BROAD={broad}', f'HEIGHT={height}', f'MATTE={matte}')
    for height in '01':
        variants.add(light, 'VOLUMES=0', 'BROAD=0', f'HEIGHT={height}', 'DAMP=1')
    variants.add(light, 'VOLUMES=0', 'BROAD=3', 'HEIGHT=0', 'HALF=1')
    if for_measuring:
        for broad, test in ('20', '36'):
            variants.add(light, 'VOLUMES=1', f'BROAD={broad}', 'HEIGHT=0', f'TEST={test}')

    for source in variants.sources(rb'struct Vertex \{ float4 pos[^\0]+'):
        variants.add(source, target='vs_3_0')
    for source in variants.sources(rb'struct Out\s*\{ float4 pos : POSITION[^\0]+'):  # SlAntiAliasing.cpp's
        variants.add(source, target='vs_3_0')
    for source in variants.sources(rb'struct In\n?[^\0]{300,}'):
        if b'main(' in source:
            for reach in '12':
                variants.add(source, f'REACH={reach}')


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    variants = Variants()
    add_all(variants, for_measuring='-t' in sys.argv)
    # what an earlier text of a shader left behind would only take room in the app
    stale = [path for path in OUT.iterdir() if path.suffix in ('.hlsl', '.cso') and path.stem not in variants.wanted]
    for path in stale:
        path.unlink()
    print(len(variants.wanted), 'variants;', len(stale), 'files of earlier ones removed')


if __name__ == '__main__':
    main()
