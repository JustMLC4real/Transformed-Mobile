package nl.sasrt.sound;

import java.io.IOException;
import java.nio.ByteBuffer;
import nl.sasrt.common.Bytes;
import nl.sasrt.common.Words;

/**
 * The code books that the game's music is unpacked with. They stand in the game's program: a table of pointers, and
 * elsewhere the data from the first pointer to the last (host/sound/codebooks_file.cpp looks for them in the same way).
 */
final class CodeBooks {
  private static final int COUNT = 599;
  private static final int DATA_SIZE = 71991;
  private static final int TABLE_SIZE = COUNT * 4;

  // Where a Windows program tells its things.
  private static final int PE_HEAD_PLACE = 0x3c;
  private static final int SECTION_SIZE = 40;

  /** The table, with the places counted from the first book, and the data after it. */
  static byte[] of(byte[] program) throws IOException {
    ByteBuffer in = Bytes.littleEndian(program);
    for (int table = 0; table + TABLE_SIZE <= program.length; table += 4) {
      if (!isTable(in, table)) {
        continue;
      }
      int first = in.getInt(table);
      int data = placeInFile(in, first);
      if (data == 0 || data + DATA_SIZE > program.length) {
        continue;
      }
      ByteBuffer books = Bytes.littleEndian(new byte[TABLE_SIZE + DATA_SIZE]);
      for (int i = 0; i < COUNT; i++) {
        books.putInt(in.getInt(table + i * 4) - first);
      }
      return books.put(program, data, DATA_SIZE).array();
    }
    throw new IOException(Words.say("the file is damaged"));
  }

  private static boolean isTable(ByteBuffer in, int table) {
    int last = table + (COUNT - 1) * 4;
    if (in.getInt(last) - in.getInt(table) != DATA_SIZE) {
      return false;
    }
    for (int place = table; place < last; place += 4) {
      if (in.getInt(place) >= in.getInt(place + 4)) {
        return false;
      }
    }
    return true;
  }

  /** Where in the file it is what the running program has at an address; 0 when that isn't in the file. */
  private static int placeInFile(ByteBuffer in, int address) {
    int peHead = in.getInt(PE_HEAD_PLACE);
    int sectionCount = in.getShort(peHead + 6);
    int sections = peHead + 24 + in.getShort(peHead + 20);
    int relative = address - in.getInt(peHead + 52);
    int place = 0;
    for (int i = 0; i < sectionCount; i++) {
      int section = sections + i * SECTION_SIZE;
      int start = in.getInt(section + 12);
      int size = in.getInt(section + 16);
      if (relative >= start && relative - start < size) {
        place = relative - start + in.getInt(section + 20);
      }
    }
    return place;
  }
}
