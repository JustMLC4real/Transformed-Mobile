package nl.sasrt.install;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.zip.Adler32;
import java.util.zip.CRC32;
import java.util.zip.DataFormatException;
import java.util.zip.Inflater;

/**
 * An icon out of an iOS version or the PC version's program, as a picture that Android can read. What comes out has to be the same to the last bit
 * everywhere, on every device and on the computer that builds the app, as it is signed beforehand (OwnPackage). So
 * nothing of Android works on it, and nothing is packed in a way of which there are several.
 */
final class IconFile {
  private static final int SMALLEST = 48;
  private static final int LARGEST = 2048;

  private static final byte[] PNG_MARK = {(byte) 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
  private static final int CHUNK_HEAD = 0x49484452; // IHDR
  private static final int CHUNK_DATA = 0x49444154; // IDAT
  private static final int CHUNK_END = 0x49454e44; // IEND
  private static final int BITMAP_HEAD = 40;
  private static final int COLOURS = 2;
  private static final int COLOURS_WITH_ALPHA = 6;
  /** The longest stretch that goes in a zlib stream without being packed. */
  private static final int LONGEST_STRETCH = 0xffff;

  /** Apple's own kind of PNG and a program's bitmap become an ordinary PNG; any other picture stays as it is. */
  static byte[] readable(byte[] file) throws DataFormatException {
    return isApples(file) ? ordinaryPng(file) : isBitmap(file) ? pngOfBitmap(file) : file;
  }

  /** Whether it is an icon as a program has it (ProgramIcon): that begins with the size of its head. */
  static boolean isBitmap(byte[] file) {
    return file.length > BITMAP_HEAD && ByteBuffer.wrap(file).order(ByteOrder.LITTLE_ENDIAN).getInt(0) == BITMAP_HEAD;
  }

  /** The lowest row comes first, and blue before red. The icon is opaque. */
  private static byte[] pngOfBitmap(byte[] file) throws DataFormatException {
    ByteBuffer in = ByteBuffer.wrap(file).order(ByteOrder.LITTLE_ENDIAN);
    int size = in.getInt(4);
    int rowSize = size * 4;
    boolean isWhole = size >= SMALLEST && size <= LARGEST && file.length >= BITMAP_HEAD + rowSize * size;
    if (!isWhole || in.getInt(8) != 2 * size || in.getShort(14) != 32) { // (twice as high: with a mask below it)
      throw new DataFormatException();
    }
    byte[] rows = new byte[(rowSize + 1) * size];
    for (int row = 0; row < size; row++) {
      System.arraycopy(file, BITMAP_HEAD + rowSize * (size - 1 - row), rows, (rowSize + 1) * row + 1, rowSize);
    }
    return png(redFirst(rows, size, size, 4), size, size);
  }

  /** Whether it is Apple's own kind of PNG: that begins with a piece called CgBI. */
  private static boolean isApples(byte[] file) {
    return file.length > 16 && file[12] == 'C' && file[13] == 'g' && file[14] == 'B' && file[15] == 'I';
  }

  /** Apple's kind has no zlib header, and blue comes first. The icons are opaque. */
  private static byte[] ordinaryPng(byte[] file) throws DataFormatException {
    ByteBuffer in = ByteBuffer.wrap(file);
    int width = 0;
    int height = 0;
    int channels = 4;
    ByteArrayOutputStream packed = new ByteArrayOutputStream();
    int place = PNG_MARK.length;
    while (place + 12 <= file.length) {
      int size = in.getInt(place);
      int kind = in.getInt(place + 4);
      int content = place + 8;
      if (size < 0 || size > file.length - content) {
        throw new DataFormatException();
      }
      if (kind == CHUNK_HEAD) {
        width = in.getInt(content);
        height = in.getInt(content + 4);
        int bits = file[content + 8];
        boolean isInterlaced = file[content + 12] != 0;
        if (bits != 8 || isInterlaced) {
          throw new DataFormatException();
        }
        channels = file[content + 9] == COLOURS_WITH_ALPHA ? 4 : 3;
      }
      if (kind == CHUNK_DATA) {
        packed.write(file, content, size);
      }
      place += 12 + size;
    }
    if (width < SMALLEST || width != height || width > LARGEST) {
      throw new DataFormatException();
    }
    int rowSize = width * channels;
    byte[] rows = inflate(packed.toByteArray(), (rowSize + 1) * height); // each row has its filter before it
    for (int row = 0; row < height; row++) {
      undoFilter(rows, row, rowSize, channels);
    }
    return png(redFirst(rows, width, height, channels), width, height);
  }

  private static byte[] inflate(byte[] packed, int size) throws DataFormatException {
    byte[] unpacked = new byte[size];
    Inflater inflater = new Inflater(true);
    inflater.setInput(packed);
    int done = 0;
    while (done < size) {
      int count = inflater.inflate(unpacked, done, size - done);
      if (count == 0) {
        throw new DataFormatException();
      }
      done += count;
    }
    inflater.end();
    return unpacked;
  }

  /** Every byte of a PNG is stored as the difference with what the row's filter expects from the bytes around it. */
  private static void undoFilter(byte[] rows, int row, int rowSize, int channels) {
    int start = row * (rowSize + 1) + 1;
    int filter = rows[start - 1];
    for (int i = 0; i < rowSize; i++) {
      int place = start + i;
      int above = place - rowSize - 1;
      int left = i >= channels ? rows[place - channels] & 0xff : 0;
      int up = row > 0 ? rows[above] & 0xff : 0;
      int upLeft = i >= channels && row > 0 ? rows[above - channels] & 0xff : 0;
      rows[place] += (byte) expected(filter, left, up, upLeft);
    }
  }

  private static int expected(int filter, int left, int up, int upLeft) {
    switch (filter) {
      case 0:
        return 0;
      case 1:
        return left;
      case 2:
        return up;
      case 3:
        return (left + up) / 2;
      default:
        return nearest(left + up - upLeft, left, up, upLeft);
    }
  }

  /** Whichever of the three is nearest to the estimate, the first one when it is a tie ("Paeth"). */
  private static int nearest(int estimate, int left, int up, int upLeft) {
    int toLeft = Math.abs(estimate - left);
    int toUp = Math.abs(estimate - up);
    int toUpLeft = Math.abs(estimate - upLeft);
    if (toLeft <= toUp && toLeft <= toUpLeft) {
      return left;
    }
    return toUp <= toUpLeft ? up : upLeft;
  }

  /** The rows without alpha, each with a zero before it: no filter. */
  private static byte[] redFirst(byte[] rows, int width, int height, int channels) {
    byte[] ordinary = new byte[(width * 3 + 1) * height];
    int to = 0;
    for (int y = 0; y < height; y++) {
      int from = y * (width * channels + 1) + 1;
      to++;
      for (int x = 0; x < width; x++, from += channels) {
        ordinary[to++] = rows[from + 2];
        ordinary[to++] = rows[from + 1];
        ordinary[to++] = rows[from];
      }
    }
    return ordinary;
  }

  private static byte[] png(byte[] rows, int width, int height) {
    ByteBuffer head = ByteBuffer.allocate(13).putInt(width).putInt(height).put((byte) 8).put((byte) COLOURS);
    ByteArrayOutputStream out = new ByteArrayOutputStream(rows.length + 1000);
    out.write(PNG_MARK, 0, PNG_MARK.length);
    writeChunk(out, CHUNK_HEAD, head.array());
    writeChunk(out, CHUNK_DATA, unpackedZlib(rows));
    writeChunk(out, CHUNK_END, new byte[0]);
    return out.toByteArray();
  }

  /** A chunk: the size of its content, its kind, the content, and a checksum of the last two. */
  private static void writeChunk(ByteArrayOutputStream out, int kind, byte[] content) {
    ByteBuffer chunk = ByteBuffer.allocate(content.length + 12).putInt(content.length).putInt(kind).put(content);
    CRC32 sum = new CRC32();
    sum.update(chunk.array(), 4, content.length + 4);
    chunk.putInt((int) sum.getValue());
    out.write(chunk.array(), 0, chunk.capacity());
  }

  /** A zlib stream that says of every stretch that it isn't packed. */
  private static byte[] unpackedZlib(byte[] data) {
    ByteArrayOutputStream out = new ByteArrayOutputStream(data.length + 100);
    out.write(0x78);
    out.write(0x01);
    for (int at = 0; at < data.length; at += LONGEST_STRETCH) {
      int size = Math.min(LONGEST_STRETCH, data.length - at);
      out.write(at + size == data.length ? 1 : 0); // whether it is the last one
      out.write(size);
      out.write(size >> 8);
      out.write(~size);
      out.write(~size >> 8);
      out.write(data, at, size);
    }
    Adler32 sum = new Adler32();
    sum.update(data);
    byte[] end = ByteBuffer.allocate(4).putInt((int) sum.getValue()).array();
    out.write(end, 0, end.length);
    return out.toByteArray();
  }
}
