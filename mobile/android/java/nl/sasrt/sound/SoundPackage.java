package nl.sasrt.sound;

import java.io.BufferedOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.Set;
import nl.sasrt.common.Bytes;
import nl.sasrt.common.Words;

/**
 * Copies a few files out of one of the game's sound packages (.pck, of the sound library Wwise) into a small package of
 * the same kind.
 *
 * <p>A package begins with "AKPK" and the size of its head. In the head: a version, the sizes of its lists, the names
 * of the languages, the list of the banks and that of the streams. A list is a count and five numbers for each file:
 * its number, the unit that its place is told in, its size, its place and its language. Some packages have a fourth
 * list, which shifts the first by four bytes.
 */
final class SoundPackage {
  private static final byte[] KIND = {'A', 'K', 'P', 'K'};
  private static final int LARGEST_HEAD = 1 << 24;
  private static final int LARGEST_FILE = 1 << 26;
  private static final int ENTRY_SIZE = 20;
  /** The files begin at a multiple of this. */
  private static final int UNIT = 16;

  /** A file in the package. */
  private static final class Entry {
    int number;
    int size;
    long place;
    int language;
  }

  /** Banks: whether the files are in the list of the banks, else in that of the streams. */
  static void copySome(Sounds.Source from, boolean banks, Set<Integer> wanted, File to) throws IOException {
    try (InputStream in = from.open(); OutputStream out = new BufferedOutputStream(new FileOutputStream(to), 1 << 18)) {
      byte[] kindAndSize = Bytes.read(in, 8);
      if (kindAndSize.length < 8 || !isPackage(kindAndSize)) {
        throw damaged();
      }
      int headSize = Bytes.littleEndian(kindAndSize).getInt(4);
      if (headSize < 20 || headSize > LARGEST_HEAD) {
        throw damaged();
      }
      byte[] head = Bytes.read(in, headSize); // (from the version on)
      if (head.length < headSize) {
        throw damaged();
      }
      ByteBuffer numbers = Bytes.littleEndian(head);
      int languagesSize = numbers.getInt(4);
      int banksSize = numbers.getInt(8);
      int streamsSize = numbers.getInt(12);
      boolean hasFourthList = languagesSize + banksSize + streamsSize + 16 < headSize;
      int languagesPlace = hasFourthList ? 20 : 16;
      int listPlace = languagesPlace + languagesSize + (banks ? 0 : banksSize);
      List<Entry> entries = find(numbers, listPlace, wanted);

      byte[] languages = new byte[languagesSize];
      System.arraycopy(head, languagesPlace, languages, 0, languagesSize);
      out.write(headFor(entries, banks, languages));
      copy(in, 8 + headSize, entries, out);
    }
  }

  private static boolean isPackage(byte[] start) {
    for (int i = 0; i < KIND.length; i++) {
      if (start[i] != KIND[i]) {
        return false;
      }
    }
    return true;
  }

  /** The wanted ones of a list, in the order in which they lie in the package. */
  private static List<Entry> find(ByteBuffer head, int listPlace, Set<Integer> wanted) throws IOException {
    List<Entry> found = new ArrayList<>();
    int count = head.getInt(listPlace);
    for (int i = 0; i < count; i++) {
      int place = listPlace + 4 + i * ENTRY_SIZE;
      int number = head.getInt(place);
      if (!wanted.contains(number)) {
        continue;
      }
      Entry entry = new Entry();
      entry.number = number;
      int unit = Math.max(1, head.getInt(place + 4));
      entry.size = head.getInt(place + 8);
      entry.place = (head.getInt(place + 12) & 0xffffffffL) * unit;
      entry.language = head.getInt(place + 16);
      found.add(entry);
    }
    if (found.size() != wanted.size()) {
      throw damaged();
    }
    found.sort(Comparator.comparingLong(entry -> entry.place));
    return found;
  }

  private static byte[] headFor(List<Entry> entries, boolean banks, byte[] languages) {
    int emptyListSize = 4;
    int listSize = 4 + ENTRY_SIZE * entries.size();
    int size = 24 + languages.length + listSize + emptyListSize;
    long place = aligned(size);
    ByteBuffer head = Bytes.littleEndian(new byte[(int) place]);
    head.put(KIND)
        .putInt(16 + languages.length + listSize + emptyListSize)
        .putInt(1)
        .putInt(languages.length)
        .putInt(banks ? listSize : emptyListSize)
        .putInt(banks ? emptyListSize : listSize)
        .put(languages);
    if (!banks) {
      head.putInt(0);
    }
    head.putInt(entries.size());
    for (Entry entry : entries) {
      head.putInt(entry.number).putInt(UNIT).putInt(entry.size).putInt((int) (place / UNIT)).putInt(entry.language);
      place += aligned(entry.size);
    }
    if (banks) {
      head.putInt(0);
    }
    return head.array();
  }

  private static long aligned(int size) {
    return size + UNIT - 1 & -UNIT;
  }

  /** The files themselves, one after the other; the stream is at this place of the package. */
  private static void copy(InputStream in, long place, List<Entry> entries, OutputStream out) throws IOException {
    for (Entry entry : entries) {
      if (entry.size < 0 || entry.size > LARGEST_FILE || entry.place < place) {
        throw damaged();
      }
      skip(in, entry.place - place);
      byte[] data = Bytes.read(in, entry.size);
      if (data.length != entry.size) {
        throw damaged();
      }
      out.write(data);
      out.write(new byte[(int) aligned(entry.size) - entry.size]);
      place = entry.place + entry.size;
    }
  }

  private static void skip(InputStream in, long count) throws IOException {
    long left = count;
    while (left > 0) {
      long skipped = in.skip(left);
      if (skipped <= 0) { // (it may skip nothing without being at its end)
        if (in.read() < 0) {
          throw damaged();
        }
        skipped = 1;
      }
      left -= skipped;
    }
  }

  private static IOException damaged() {
    return new IOException(Words.say("the file is damaged"));
  }
}
