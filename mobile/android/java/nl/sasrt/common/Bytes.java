package nl.sasrt.common;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Small things with data that several classes need. */
public final class Bytes {
  /** To read or write numbers in this data the way zips, Windows and the game store them: lowest byte first. */
  public static ByteBuffer littleEndian(byte[] data) {
    return ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
  }

  /** Everything up to the end. (InputStream has this itself only since Android 13, and so it is for the next one.) */
  public static byte[] readAll(InputStream in) throws IOException {
    return read(in, Integer.MAX_VALUE);
  }

  /** This many bytes, or fewer when the end comes sooner. */
  public static byte[] read(InputStream in, int most) throws IOException {
    ByteArrayOutputStream data = new ByteArrayOutputStream();
    byte[] block = new byte[Math.min(most, 1 << 16)];
    int count;
    while (data.size() < most && (count = in.read(block, 0, Math.min(block.length, most - data.size()))) > 0) {
      data.write(block, 0, count);
    }
    return data.toByteArray();
  }

  /** As checksums are usually written: two small letters or digits for each byte. */
  public static String hex(byte[] data) {
    StringBuilder text = new StringBuilder();
    for (byte value : data) {
      text.append(String.format("%02x", value));
    }
    return text.toString();
  }
}
