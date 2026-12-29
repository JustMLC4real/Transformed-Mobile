"""Compiles the programs of the chip test (host/chip/programs.hlsl) into build/gen/chip_programs.inl.

usage: python scripts/chip_programs.py
"""
import re
import struct

from common import BUILD, PORT, write_if_changed
from make_shaders import compile_source, load_compiler

SOURCE = PORT / 'host/chip/programs.hlsl'
MADE = BUILD / 'gen/chip_programs.inl'
PROGRAM = re.compile(r'^// ([vp]s_3_0)\n[\w ]*?(\w+)\(', re.MULTILINE)
NUMBERS_IN_LINE = 10


def main():
    source = SOURCE.read_text(encoding='utf-8')
    compiler = load_compiler()
    text = '// Made by scripts/chip_programs.py.\n'
    for target, name in PROGRAM.findall(source):
        code, messages = compile_source(compiler, source.encode(), name.encode(), target.encode())
        if code is None:
            raise SystemExit(f'{SOURCE.name}: {name}: {messages}')
        numbers = [f'0x{number:08x}' for number, in struct.iter_unpack('<I', code)]
        lines = (', '.join(numbers[i:i + NUMBERS_IN_LINE]) for i in range(0, len(numbers), NUMBERS_IN_LINE))
        text += f'const DWORD k{name}[] = {{\n\t' + ',\n\t'.join(lines) + '};\n'
    MADE.parent.mkdir(parents=True, exist_ok=True)
    write_if_changed(MADE, text)


if __name__ == '__main__':
    main()
