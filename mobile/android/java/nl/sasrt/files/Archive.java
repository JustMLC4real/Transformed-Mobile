package nl.sasrt.files;

import android.os.ParcelFileDescriptor;
import java.io.Closeable;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import nl.sasrt.common.Words;

/**
 * A .rar, .7z or .tar and the like (android/native/archive.cpp). It is read from front to back; to go back it begins anew, so
 * its files are best taken in their order.
 */
final class Archive implements Closeable {
  /** What next() of the native side gives. */
  private static final int A_FILE = 1;
  private static final int HAS_A_PASSWORD = -2;

  static {
    System.loadLibrary("sasrt");
  }

  private static native long open(int file);

  private static native int next(long handle);

  private static native byte[] name(long handle);

  private static native long size(long handle);

  private static native int read(long handle, byte[] to, int offset, int count);

  private static native void close(long handle);

  private final ParcelFileDescriptor file;
  private long handle;
  private int number = -1; // which of its files it is at
  private Object reader; // the stream that reads from it at the moment

  Archive(ParcelFileDescriptor file) throws IOException {
    this.file = file;
    begin();
  }

  private void begin() throws IOException {
    close(handle);
    number = -1;
    handle = open(file.dup().detachFd());
    if (handle == 0) {
      throw new IOException(Words.say("this kind of file cannot be opened"));
    }
  }

  /** On to the next file; whether there is one. */
  boolean next() throws IOException {
    reader = null;
    int found = next(handle);
    if (found == HAS_A_PASSWORD) {
      throw new IOException(Words.say("the file has a password"));
    }
    if (found < 0) {
      throw new IOException(Words.say(number < 0 ? "this kind of file cannot be opened" : "the file is damaged"));
    }
    number++;
    return found == A_FILE;
  }

  /** The number of the file that it is at. */
  int number() {
    return number;
  }

  String name() {
    return new String(name(handle), StandardCharsets.UTF_8).replace('\\', '/');
  }

  /** The file's size, or less than 0 when it is not a file but a folder or the like. */
  long size() {
    return size(handle);
  }

  /** The content of the file with this number. The stream is good until the archive goes on to another file. */
  InputStream stream(int wanted, long size) throws IOException {
    if (number >= wanted || handle == 0) {
      begin();
    }
    while (number < wanted) {
      if (!next()) {
        throw new IOException(Words.say("the file is damaged"));
      }
    }
    Object me = new Object();
    reader = me;
    return new BlockStream() {
      private long done;

      @Override
      public int read(byte[] to, int offset, int count) throws IOException {
        if (count == 0) {
          return 0;
        }
        if (reader != me) {
          throw new IOException("read out of order");
        }
        int got = Archive.read(handle, to, offset, count);
        if (got < 0 || got == 0 && done != size) {
          throw new IOException(Words.say("the file is damaged"));
        }
        done += got;
        return got == 0 ? -1 : got;
      }
    };
  }

  @Override
  public void close() throws IOException {
    close(handle);
    handle = 0;
    file.close();
  }
}
