package nl.sasrt.common;

import android.content.Context;
import android.net.Uri;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;

/** Writes files in such a way that a phone that goes out in the middle leaves no half ones that look whole. */
public final class SafeFiles {
  /** What a file is called until all of it is there. */
  public static final String UNFINISHED = ".part";

  /**
   * Waits until these files (or what is in these folders) are really on the disk: a phone that goes out just after must
   * not leave empty files behind a mark that says they are there.
   */
  public static void settle(File... files) throws IOException {
    for (File file : files) {
      if (file.isDirectory()) {
        settle(file.listFiles());
      } else if (file.isFile()) {
        try (FileInputStream in = new FileInputStream(file)) {
          in.getFD().sync();
        }
      }
    }
  }

  /** Writes a file, which has its name only once all of it is on the disk. */
  public static void write(File to, byte[] data) throws IOException {
    File unfinished = new File(to.getPath() + UNFINISHED);
    to.getParentFile().mkdirs();
    try (OutputStream out = new FileOutputStream(unfinished)) {
      out.write(data);
    }
    settle(unfinished);
    rename(unfinished, to);
  }

  /** Writes it in a file that the player chose the place of. */
  public static void write(Context context, Uri to, byte[] data) throws IOException {
    try (OutputStream out = context.getContentResolver().openOutputStream(to, "wt")) {
      if (out == null) {
        throw new IOException(String.valueOf(to.getLastPathSegment()));
      }
      out.write(data);
    } catch (SecurityException e) {
      throw new IOException(e);
    }
  }

  static void rename(File from, File to) throws IOException {
    if (!from.renameTo(to)) {
      throw new IOException(to.getName());
    }
  }

  /** Deletes a file, or a folder with all that is in it. */
  public static void wipe(File file) {
    File[] inside = file.listFiles();
    if (inside != null) {
      for (File each : inside) {
        wipe(each);
      }
    }
    file.delete();
  }
}
