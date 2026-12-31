package nl.sasrt.files;

import java.io.IOException;
import java.io.InputStream;

/** A stream that is made to be read in blocks: a single byte is a block of one. */
abstract class BlockStream extends InputStream {
  @Override
  public int read() throws IOException {
    byte[] one = new byte[1];
    return read(one, 0, 1) == 1 ? one[0] & 0xff : -1;
  }

  @Override public abstract int read(byte[] to, int offset, int count) throws IOException;
}
