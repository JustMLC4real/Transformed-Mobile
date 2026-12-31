package nl.sasrt.files;

import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import nl.sasrt.common.Words;

/**
 * A stretch of an open file, that can be read from any place in it: a whole file, or one that lies in a zip as it is.
 */
final class FileZone {
  private final FileInputStream file;
  private final FileChannel channel;
  /** The number of the open file, for the native code. */
  final int descriptor;
  /** Where the stretch begins in the file. */
  final long start;
  final long size;

  FileZone(FileInputStream file, int descriptor, long start, long size) {
    this.file = file;
    this.descriptor = descriptor;
    this.start = start;
    this.size = size;
    channel = file.getChannel();
  }

  /** A stretch of this one. */
  FileZone part(long from, long partSize) {
    return new FileZone(file, descriptor, start + from, partSize);
  }

  /** So many bytes from a place in it on. */
  ByteBuffer read(long from, int count) throws IOException {
    if (from < 0 || count < 0 || from + count > size) {
      throw new IOException(Words.say("the file is damaged"));
    }
    ByteBuffer data = ByteBuffer.allocate(count).order(ByteOrder.LITTLE_ENDIAN);
    while (data.hasRemaining()) {
      if (channel.read(data, start + from + data.position()) <= 0) {
        throw new IOException(Words.say("the file is damaged"));
      }
    }
    data.flip();
    return data;
  }

  InputStream stream(long from, long count) {
    return new BlockStream() {
      private long done;

      @Override
      public int read(byte[] to, int offset, int wanted) throws IOException {
        if (wanted == 0) {
          return 0;
        }
        if (done >= count) {
          return -1;
        }
        int most = (int) Math.min(wanted, count - done);
        int got = channel.read(ByteBuffer.wrap(to, offset, most), start + from + done);
        if (got > 0) {
          done += got;
        }
        return got;
      }

      @Override
      public long skip(long wanted) {
        long skipped = Math.max(0, Math.min(wanted, count - done));
        done += skipped;
        return skipped;
      }
    };
  }
}
