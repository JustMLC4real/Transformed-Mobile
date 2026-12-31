"""For iOS: keeps the system from running the game's constructors.

They call functions of the host, so the host runs them itself, once it has given the game those functions
(guest/include/GameImage.h). Android's linker puts them in a list of their own (guest/constructors.ld). Apple's has no such
thing: it takes the list of each object by its kind, and the system runs it while it loads the library. So that list gets
another name in the object itself, and the kind of ordinary data. The linker then puts all of them together, in the order
of the objects, and link_guest.py asks for the start and the end.
"""
import struct

SEGMENT, SECTION = b'__DATA', b'__game_ctors'

MAGIC_64 = 0xFEEDFACF
HEADER_SIZE, COMMAND_COUNT_AT = 32, 16
LC_SEGMENT_64 = 0x19
SEGMENT_COMMAND_SIZE, SECTION_COUNT_AT = 72, 64
SECTION_SIZE, FLAGS_AT = 80, 64
KIND_MASK, KIND_CONSTRUCTORS = 0xFF, 9
NO_DEAD_STRIP = 0x10000000  # nothing in the game names them


def hold_constructors(object_file):
    """Changes the object file. One without constructors stays as it is."""
    data = bytearray(object_file.read_bytes())
    if struct.unpack_from('<I', data)[0] != MAGIC_64:
        raise ValueError(f'{object_file} is not an object of 64 bits')
    at = HEADER_SIZE
    for _ in range(struct.unpack_from('<I', data, COMMAND_COUNT_AT)[0]):
        command, size = struct.unpack_from('<II', data, at)
        if command == LC_SEGMENT_64:
            for number in range(struct.unpack_from('<I', data, at + SECTION_COUNT_AT)[0]):
                rename_constructors(data, at + SEGMENT_COMMAND_SIZE + number * SECTION_SIZE)
        at += size
    object_file.write_bytes(data)


def rename_constructors(data, section):
    flags = struct.unpack_from('<I', data, section + FLAGS_AT)[0]
    if flags & KIND_MASK == KIND_CONSTRUCTORS:
        struct.pack_into('<16s16s', data, section, SECTION, SEGMENT)
        struct.pack_into('<I', data, section + FLAGS_AT, NO_DEAD_STRIP)
