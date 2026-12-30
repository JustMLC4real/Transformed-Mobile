package nl.sasrt.install;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * The largest icon in a Windows program, as it lies there: a bitmap without the head that a file would have. For a player
 * without the iOS version it is the app's icon (Own). This runs on the maker's computer as well (OwnPackage).
 */
final class ProgramIcon {
  private static final short PROGRAM = 0x5a4d; // MZ
  private static final int HEAD_PLACE = 0x3c;
  /** From the head's start: how many sections, the size of the rest of the head, and that itself. */
  private static final int SECTIONS = 6;
  private static final int REST_SIZE = 20;
  private static final int REST = 24;
  /** In the rest of the head of a 32-bit program: where the resources are, in memory. */
  private static final int RESOURCES = 96 + 2 * 8;
  private static final int SECTION_SIZE = 40;

  private static final int ICON = 3; // the kind of resource
  /** A list of resources: its size, and that of an entry. */
  private static final int LIST_HEAD = 16;
  private static final int LIST_ENTRY = 8;
  private static final int IS_LIST = 0x80000000;

  private final ByteBuffer in;
  private final int sections;
  private final int sectionCount;
  private final int resources;
  private byte[] largest;

  private ProgramIcon(byte[] program) {
    in = ByteBuffer.wrap(program).order(ByteOrder.LITTLE_ENDIAN);
    int head = in.getInt(HEAD_PLACE);
    sectionCount = in.getShort(head + SECTIONS);
    sections = head + REST + in.getShort(head + REST_SIZE);
    resources = placeOf(in.getInt(head + REST + RESOURCES));
  }

  static boolean isProgram(byte[] file) {
    return file.length > HEAD_PLACE + 4 && ByteBuffer.wrap(file).order(ByteOrder.LITTLE_ENDIAN).getShort(0) == PROGRAM;
  }

  /** Null when there is none. */
  static byte[] largest(byte[] program) {
    try {
      ProgramIcon icon = new ProgramIcon(program);
      icon.look(0, 0);
      return icon.largest;
    } catch (IndexOutOfBoundsException | IllegalArgumentException e) {
      return null; // (it is damaged, or something else)
    }
  }

  /** Where in the file something is that has this place in memory. */
  private int placeOf(int address) {
    for (int i = 0; i < sectionCount; i++) {
      int section = sections + SECTION_SIZE * i;
      int start = in.getInt(section + 12);
      if (address >= start && address < start + in.getInt(section + 16)) {
        return address - start + in.getInt(section + 20);
      }
    }
    throw new IllegalArgumentException();
  }

  /** The lists are three deep: the kind, the number, the language. */
  private void look(int list, int depth) {
    int count = in.getShort(resources + list + 12) + in.getShort(resources + list + 14);
    for (int i = 0; i < count; i++) {
      int entry = resources + list + LIST_HEAD + LIST_ENTRY * i;
      int to = in.getInt(entry + 4);
      if (depth == 0 && in.getInt(entry) != ICON) {
        continue;
      }
      if ((to & IS_LIST) != 0 && depth < 3) {
        look(to & ~IS_LIST, depth + 1);
      } else {
        take(resources + to);
      }
    }
  }

  private void take(int description) {
    byte[] icon = new byte[in.getInt(description + 4)];
    if (largest == null || icon.length > largest.length) {
      ByteBuffer from = in.duplicate();
      from.position(placeOf(in.getInt(description)));
      from.get(icon);
      largest = icon;
    }
  }
}
