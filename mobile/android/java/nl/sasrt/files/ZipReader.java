package nl.sasrt.files;

import android.os.ParcelFileDescriptor;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.CRC32;
import java.util.zip.Inflater;
import java.util.zip.InflaterInputStream;
import java.util.zip.ZipException;
import nl.sasrt.common.Words;

/**
 * Reads a zip, wherever it lies: in a file, or as it is in another zip. Also the large ones (Zip64), and Deflate64,
 * which Android's own reader does not know.
 */
final class ZipReader {
  private static final int ANY_KIND = 0x4b50; // "PK"
  private static final int FILE_HEAD = 0x04034b50;
  private static final int LIST_ENTRY = 0x02014b50;
  private static final int LIST_END = 0x06054b50;
  private static final int LARGE_LIST_END = 0x06064b50;
  private static final int LARGE_LIST_END_PLACE = 0x07064b50;
  private static final int FILE_HEAD_SIZE = 30;
  private static final int LIST_ENTRY_SIZE = 46;
  private static final int LIST_END_SIZE = 22;
  private static final int LARGE_LIST_END_SIZE = 56;
  private static final int LARGE_LIST_END_PLACE_SIZE = 20;
  /** The end may have a note of this length after it. */
  private static final int LONGEST_NOTE = 65535;
  private static final int LARGEST_LIST = 64 << 20;

  private static final int IS_ENCRYPTED = 1; // a flag
  /** The extra data with the sizes that don't fit in 32 bits, and what stands in their usual place. */
  private static final int LARGE_SIZES = 1;
  private static final long TOO_LARGE = 0xffffffffL;

  private static final int NOT_PACKED = 0;
  private static final int DEFLATE = 8;
  private static final int DEFLATE64 = 9; // what Windows itself makes of large files

  static boolean isZip(FileZone zone) throws IOException {
    if (zone.size < LIST_END_SIZE) {
      throw new IOException(Words.say("this kind of file cannot be opened"));
    }
    return (zone.read(0, 4).getInt(0) & 0xffff) == ANY_KIND;
  }

  /**
   * The files in a zip, each with this before its path. Null when one of them is packed in a way that isn't known here
   * (Archive may know it).
   */
  static List<SuppliedFile> list(FileZone zip, String pathBefore) throws IOException {
    ByteBuffer list = readList(zip);
    int size = list.capacity();
    List<SuppliedFile> files = new ArrayList<>();
    int place = 0;
    while (place + LIST_ENTRY_SIZE <= size && list.getInt(place) == LIST_ENTRY) {
      int nameSize = unsignedShort(list, place + 28);
      int extraSize = unsignedShort(list, place + 30);
      int noteSize = unsignedShort(list, place + 32);
      int next = place + LIST_ENTRY_SIZE + nameSize + extraSize + noteSize;
      if (next > size) {
        throw damaged();
      }
      ZippedFile file = readEntry(zip, list, place, pathBefore);
      if (!file.path.endsWith("/")) {
        if ((list.getShort(place + 8) & IS_ENCRYPTED) != 0) {
          throw new IOException(Words.say("the file has a password"));
        }
        if (!file.isKnownMethod()) {
          return null;
        }
        files.add(file);
      }
      place = next;
    }
    return files;
  }

  /** The list of the files stands before the end, which says where it is. */
  private static ByteBuffer readList(FileZone zip) throws IOException {
    int tailSize = (int) Math.min(zip.size, LONGEST_NOTE + LIST_END_SIZE);
    ByteBuffer tail = zip.read(zip.size - tailSize, tailSize);
    int end = tailSize - LIST_END_SIZE;
    while (end >= 0 && tail.getInt(end) != LIST_END) {
      end--;
    }
    if (end < 0) {
      throw damaged();
    }
    long size = unsignedInt(tail, end + 12);
    long place = unsignedInt(tail, end + 16);
    int largeEndPlace = end - LARGE_LIST_END_PLACE_SIZE;
    if (largeEndPlace >= 0 && tail.getInt(largeEndPlace) == LARGE_LIST_END_PLACE) {
      ByteBuffer largeEnd = zip.read(tail.getLong(largeEndPlace + 8), LARGE_LIST_END_SIZE);
      if (largeEnd.getInt(0) != LARGE_LIST_END) {
        throw damaged();
      }
      size = largeEnd.getLong(40);
      place = largeEnd.getLong(48);
    }
    if (size > LARGEST_LIST) {
      throw damaged();
    }
    return zip.read(place, (int) size);
  }

  private static ZippedFile readEntry(FileZone zip, ByteBuffer list, int place, String pathBefore) {
    int method = unsignedShort(list, place + 10);
    int sum = list.getInt(place + 16);
    long packedSize = unsignedInt(list, place + 20);
    long size = unsignedInt(list, place + 24);
    long head = unsignedInt(list, place + 42);

    int nameStart = place + LIST_ENTRY_SIZE;
    int nameSize = unsignedShort(list, place + 28);
    String name = new String(list.array(), nameStart, nameSize, StandardCharsets.UTF_8).replace('\\', '/');

    int extra = nameStart + nameSize;
    int extraEnd = extra + unsignedShort(list, place + 30);
    while (extra + 4 <= extraEnd) {
      int kind = unsignedShort(list, extra);
      int length = unsignedShort(list, extra + 2);
      int value = extra + 4;
      int valueEnd = Math.min(extraEnd, value + length);
      if (kind == LARGE_SIZES) { // only those that are needed, in this order
        if (size == TOO_LARGE && value + 8 <= valueEnd) {
          size = list.getLong(value);
          value += 8;
        }
        if (packedSize == TOO_LARGE && value + 8 <= valueEnd) {
          packedSize = list.getLong(value);
          value += 8;
        }
        if (head == TOO_LARGE && value + 8 <= valueEnd) {
          head = list.getLong(value);
        }
      }
      extra += 4 + length;
    }
    return new ZippedFile(zip, pathBefore + name, size, packedSize, head, method, sum);
  }

  private static int unsignedShort(ByteBuffer from, int place) {
    return from.getShort(place) & 0xffff;
  }

  private static long unsignedInt(ByteBuffer from, int place) {
    return from.getInt(place) & 0xffffffffL;
  }

  private static IOException damaged() {
    return new IOException(Words.say("the file is damaged"));
  }

  private static final class ZippedFile extends SuppliedFile {
    private final FileZone zip;
    private final long packedSize;
    private final long head;
    private final int method;
    private final int sum;

    ZippedFile(FileZone zip, String path, long size, long packedSize, long head, int method, int sum) {
      super(path, size);
      this.zip = zip;
      this.packedSize = packedSize;
      this.head = head;
      this.method = method;
      this.sum = sum;
    }

    boolean isKnownMethod() {
      return method == NOT_PACKED || method == DEFLATE || method == DEFLATE64;
    }

    /** Where its data begins: after its own head, whose length may differ from what the list says. */
    private long start() throws IOException {
      ByteBuffer data = zip.read(head, FILE_HEAD_SIZE);
      if (data.getInt(0) != FILE_HEAD) {
        throw damaged();
      }
      return head + FILE_HEAD_SIZE + unsignedShort(data, 26) + unsignedShort(data, 28);
    }

    @Override
    FileZone zone() throws IOException {
      return method == NOT_PACKED ? zip.part(start(), size) : null;
    }

    @Override
    InputStream open() throws IOException {
      return new CheckedStream(unpacked(), size, sum);
    }

    private InputStream unpacked() throws IOException {
      switch (method) {
        case NOT_PACKED:
          return zip.stream(start(), size);
        case DEFLATE:
          return new InflateStream(zip.stream(start(), packedSize));
        case DEFLATE64:
          return unpackDeflate64();
        default:
          throw new IOException(path);
      }
    }

    /** The native code unpacks it into a pipe, on a thread of its own. */
    private InputStream unpackDeflate64() throws IOException {
      ParcelFileDescriptor[] pipe = ParcelFileDescriptor.createPipe();
      int from = ParcelFileDescriptor.fromFd(zip.descriptor).detachFd();
      int to = pipe[1].detachFd();
      long place = zip.start + start();
      new Thread(() -> Art.unpack64(from, place, packedSize, to)).start(); // (closes both)
      return new ParcelFileDescriptor.AutoCloseInputStream(pipe[0]);
    }
  }

  /** Unpacks Deflate as it stands in a zip, without a head of its own. Such a stream may want one byte more. */
  private static final class InflateStream extends InflaterInputStream {
    private boolean hadOneMore;

    InflateStream(InputStream packed) {
      super(packed, new Inflater(true), 1 << 18);
    }

    @Override
    protected void fill() throws IOException {
      len = in.read(buf, 0, buf.length);
      if (len < 0) {
        if (hadOneMore) {
          throw damaged();
        }
        hadOneMore = true;
        buf[0] = 0;
        len = 1;
      }
      inf.setInput(buf, 0, len);
    }

    @Override
    public void close() throws IOException {
      super.close();
      inf.end();
    }
  }

  /** Tells at its end when what comes out of a zip is not what went in. */
  private static final class CheckedStream extends BlockStream {
    private final InputStream in;
    private final long size;
    private final int wantedSum;
    private final CRC32 sum = new CRC32();
    private long done;

    CheckedStream(InputStream in, long size, int wantedSum) {
      this.in = in;
      this.size = size;
      this.wantedSum = wantedSum;
    }

    @Override
    public int read(byte[] to, int offset, int count) throws IOException {
      int got;
      try {
        got = in.read(to, offset, count);
      } catch (ZipException e) {
        throw damaged();
      }
      if (got > 0) {
        sum.update(to, offset, got);
        done += got;
      }
      if (got < 0 && (done != size || (int) sum.getValue() != wantedSum)) {
        throw damaged();
      }
      return got;
    }

    @Override
    public void close() throws IOException {
      in.close();
    }
  }
}
