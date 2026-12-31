package nl.sasrt.install;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;
import java.util.function.Predicate;
import java.util.zip.CRC32;
import java.util.zip.Inflater;
import java.util.zip.InflaterInputStream;
import nl.sasrt.common.Bytes;

/**
 * Makes an app package out of another one: with some of its files replaced, and another signature (OwnPackage).
 *
 * <p>A package is a zip: the files, each with a head before it, then the list of them, then the end, which says where
 * the list is. The signature stands between the files and the list.
 */
final class ApkMaker {
  private static final int FILE_HEAD = 0x04034b50;
  private static final int LIST_ENTRY = 0x02014b50;
  private static final int LIST_END = 0x06054b50;
  private static final int FILE_HEAD_SIZE = 30;
  private static final int LIST_ENTRY_SIZE = 46;
  private static final int LIST_END_SIZE = 22;
  /** Where the end says at which place the list is. */
  private static final int LIST_PLACE_IN_END = 16;

  private static final short ZIP_VERSION = 20;
  /** The flag of a file whose size and sum come only after it. Here they are always in its head. */
  private static final int SIZE_COMES_LATER = 8;
  private static final int NOT_PACKED = 0;
  private static final int FIRST_OF_JANUARY_1980 = 0x00210000;

  /** Android reads the files that aren't packed where they lie: they have to begin at a multiple of this. */
  private static final int ALIGNMENT = 4;
  /** The same for libraries, which are mapped into memory by the page. */
  private static final int LIBRARY_ALIGNMENT = 16384;
  /** The extra data that fills the space up to such a place: its kind, its length, and the alignment (6 bytes). */
  private static final short ALIGNMENT_EXTRA = (short) 0xd935;
  private static final int ALIGNMENT_EXTRA_SIZE = 6;

  /** The signature of the package as it was. */
  private static final String OLD_SIGNATURE = "META-INF/([^/]+\\.(SF|RSA|DSA|EC)|MANIFEST\\.MF)";

  /** What a zip says of one of its files, and where that file's data is. */
  private static final class PackedFile {
    byte[] name;
    int flags;
    int method;
    int sum;
    int packedSize;
    int size;
    byte[] source;
    int start;

    String name() {
      return new String(name, StandardCharsets.UTF_8);
    }

    void replaceBy(byte[] data) {
      source = data;
      start = 0;
      method = NOT_PACKED;
      packedSize = data.length;
      size = data.length;
      CRC32 crc = new CRC32();
      crc.update(data);
      sum = (int) crc.getValue();
    }

    int alignment() {
      return name().endsWith(".so") ? LIBRARY_ALIGNMENT : ALIGNMENT;
    }

    /** How much extra data the head needs for the file to begin at a good place. */
    int extraSizeAt(int place) {
      if (method != NOT_PACKED) {
        return 0;
      }
      int alignment = alignment();
      int begin = place + FILE_HEAD_SIZE + name.length + ALIGNMENT_EXTRA_SIZE;
      return ALIGNMENT_EXTRA_SIZE + (alignment - begin % alignment) % alignment;
    }

    void putDescription(ByteBuffer to) {
      to.putShort((short) flags)
          .putShort((short) method)
          .putInt(FIRST_OF_JANUARY_1980)
          .putInt(sum)
          .putInt(packedSize)
          .putInt(size)
          .putShort((short) name.length);
    }
  }

  /** The files in a package, without its old signature. */
  private static List<PackedFile> list(byte[] apk) throws IOException {
    ByteBuffer in = Bytes.littleEndian(apk);
    int end = findEnd(in);
    int count = unsignedShort(in, end + 10);
    int listed = in.getInt(end + LIST_PLACE_IN_END);
    List<PackedFile> files = new ArrayList<>();
    for (int i = 0; i < count; i++) {
      if (in.getInt(listed) != LIST_ENTRY) {
        throw new IOException("zip");
      }
      PackedFile file = readListed(in, listed);
      listed += LIST_ENTRY_SIZE + file.name.length + unsignedShort(in, listed + 30) + unsignedShort(in, listed + 32);
      if (!file.name().matches(OLD_SIGNATURE)) {
        files.add(file);
      }
    }
    return files;
  }

  static List<String> names(byte[] apk) throws IOException {
    List<String> names = new ArrayList<>();
    for (PackedFile file : list(apk)) {
      names.add(file.name());
    }
    return names;
  }

  /** What is in one of its files, or null when there is none of that name. */
  static byte[] read(byte[] apk, String name) throws IOException {
    for (PackedFile file : list(apk)) {
      if (file.name().equals(name)) {
        InputStream data = new ByteArrayInputStream(file.source, file.start, file.packedSize);
        return Bytes.readAll(file.method == NOT_PACKED ? data : new InflaterInputStream(data, new Inflater(true)));
      }
    }
    return null;
  }

  /**
   * The package with other files in it, by their names (one that is not there is an error), without the files that are
   * to be left out, and with this signature: all that stands between the files and the list. It is always the same to
   * the last bit.
   */
  static byte[] make(byte[] apk, Map<String, byte[]> replacements, Predicate<String> isLeftOut, byte[] signature)
      throws IOException {
    ByteArrayOutputStream whole = new ByteArrayOutputStream(apk.length + (1 << 20));
    ByteArrayOutputStream list = new ByteArrayOutputStream();
    int written = 0;
    int replaced = 0;
    for (PackedFile file : list(apk)) {
      if (isLeftOut.test(file.name())) {
        continue;
      }
      byte[] replacement = replacements.get(file.name());
      if (replacement != null) {
        file.replaceBy(replacement);
        replaced++;
      }
      int place = whole.size();
      writeFile(file, whole);
      writeListed(file, place, list);
      written++;
    }
    if (replaced != replacements.size()) {
      throw new IOException("files");
    }
    whole.write(signature, 0, signature.length);
    byte[] end = listEnd(written, list.size(), whole.size());
    list.writeTo(whole);
    whole.write(end, 0, end.length);
    return whole.toByteArray();
  }

  private static int unsignedShort(ByteBuffer in, int place) {
    return in.getShort(place) & 0xffff;
  }

  private static int findEnd(ByteBuffer in) throws IOException {
    int end = in.capacity() - LIST_END_SIZE;
    while (end >= 0 && in.getInt(end) != LIST_END) {
      end--;
    }
    if (end < 0) {
      throw new IOException("zip");
    }
    return end;
  }

  private static PackedFile readListed(ByteBuffer in, int place) {
    PackedFile file = new PackedFile();
    file.flags = in.getShort(place + 8) & ~SIZE_COMES_LATER;
    file.method = in.getShort(place + 10);
    file.sum = in.getInt(place + 16);
    file.packedSize = in.getInt(place + 20);
    file.size = in.getInt(place + 24);
    int nameStart = place + LIST_ENTRY_SIZE;
    file.name = Arrays.copyOfRange(in.array(), nameStart, nameStart + unsignedShort(in, place + 28));
    int head = in.getInt(place + 42);
    file.source = in.array();
    file.start = head + FILE_HEAD_SIZE + unsignedShort(in, head + 26) + unsignedShort(in, head + 28);
    return file;
  }

  private static void writeFile(PackedFile file, ByteArrayOutputStream to) {
    int extraSize = file.extraSizeAt(to.size());
    ByteBuffer head = ByteBuffer.allocate(FILE_HEAD_SIZE + file.name.length + extraSize).order(ByteOrder.LITTLE_ENDIAN);
    head.putInt(FILE_HEAD).putShort(ZIP_VERSION);
    file.putDescription(head);
    head.putShort((short) extraSize).put(file.name);
    if (extraSize > 0) {
      head.putShort(ALIGNMENT_EXTRA).putShort((short) (extraSize - 4)).putShort((short) file.alignment());
    }
    to.write(head.array(), 0, head.capacity());
    to.write(file.source, file.start, file.packedSize);
  }

  private static void writeListed(PackedFile file, int place, ByteArrayOutputStream to) {
    ByteBuffer entry = ByteBuffer.allocate(LIST_ENTRY_SIZE + file.name.length).order(ByteOrder.LITTLE_ENDIAN);
    entry.putInt(LIST_ENTRY).putShort(ZIP_VERSION).putShort(ZIP_VERSION);
    file.putDescription(entry);
    entry
        .putShort((short) 0) // extra data
        .putShort((short) 0) // a note
        .putShort((short) 0) // the disk it is on
        .putShort((short) 0) // what is in it
        .putInt(0) // its rights
        .putInt(place)
        .put(file.name);
    to.write(entry.array(), 0, entry.capacity());
  }

  private static byte[] listEnd(int count, int listSize, int listPlace) {
    return ByteBuffer.allocate(LIST_END_SIZE)
        .order(ByteOrder.LITTLE_ENDIAN)
        .putInt(LIST_END)
        .putShort((short) 0) // which disk
        .putShort((short) 0) // the disk with the list
        .putShort((short) count) // on this disk
        .putShort((short) count)
        .putInt(listSize)
        .putInt(listPlace)
        .putShort((short) 0) // a note
        .array();
  }
}
