package nl.sasrt.files;

import android.content.Context;
import android.net.Uri;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.file.Files;
import java.util.Arrays;
import nl.sasrt.common.Bytes;
import nl.sasrt.common.SafeFiles;

/**
 * The player's progress as a file of its own: put somewhere, or taken from there. It is the game's own file, the same
 * as the PC version's (in Steam's folder userdata/.../212480/remote).
 */
public final class SaveFile {
  public static final String NAME = "ast_save.bin";
  private static final int SIZE = 600064;
  /** What the head says of the kind of file. */
  private static final int KIND = 2;

  private final File current;
  private final File previous;

  public SaveFile(Context context) {
    current = new File(context.getFilesDir(), "save/" + NAME);
    previous = new File(context.getFilesDir(), "save_before.bin");
  }

  /** Starts another folder's save as a copy of this one's, unless it has one already. */
  public static void copyIfNew(File from, File to) throws IOException {
    File source = new File(from, NAME);
    File target = new File(to, NAME);
    if (source.length() == SIZE && !target.exists()) {
      SafeFiles.write(target, Files.readAllBytes(source.toPath()));
    }
  }

  public boolean exists() {
    return current.length() == SIZE;
  }

  /** Whether there is one that was replaced by another. */
  public boolean hasPrevious() {
    return previous.length() == SIZE;
  }

  /**
   * What the game itself looks at before it takes a save (SeMemoryCardManager.cpp): the size, the kind and the sum of
   * all that follows. The head is four numbers: that sum, the kind, a sum of the data, and how many bytes of data.
   */
  static boolean isGood(byte[] data) {
    if (data.length != SIZE) {
      return false;
    }
    ByteBuffer numbers = Bytes.littleEndian(data);
    int count = (numbers.getInt(12) >>> 2) + 4;
    if (numbers.getInt(4) != KIND || count <= 4 || count > SIZE / 4) {
      return false;
    }
    int sum = 0;
    for (int i = 1; i < count; i++) {
      sum += numbers.getInt(i * 4);
    }
    return sum == numbers.getInt(0);
  }

  /** What is in the chosen file; null when that is not a save. */
  public static byte[] read(Context context, Uri from) throws IOException {
    try (InputStream in = context.getContentResolver().openInputStream(from)) {
      if (in == null) {
        throw new IOException(String.valueOf(from.getLastPathSegment()));
      }
      byte[] data = Bytes.read(in, SIZE + 1);
      return isGood(data) ? data : null;
    } catch (SecurityException e) {
      throw new IOException(e);
    }
  }

  /** Writes it there, and looks whether all of it came there. */
  public void export(Context context, Uri to) throws IOException {
    byte[] data = Files.readAllBytes(current.toPath());
    SafeFiles.write(context, to, data);
    if (!Arrays.equals(data, read(context, to))) {
      throw new IOException(NAME);
    }
  }

  /** Takes this one; the one that was there is kept. */
  public void replaceBy(byte[] data) throws IOException {
    if (current.isFile()) {
      SafeFiles.write(previous, Files.readAllBytes(current.toPath()));
    }
    SafeFiles.write(current, data);
  }

  /** The previous one back, and the other kept in its place. */
  public void restorePrevious() throws IOException {
    replaceBy(Files.readAllBytes(previous.toPath()));
  }
}
