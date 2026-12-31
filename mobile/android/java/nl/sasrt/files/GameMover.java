package nl.sasrt.files;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.CRC32;
import java.util.zip.CheckedInputStream;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.common.Words;

/** Brings the game's files from the device to an SD card, or back (GamePlace). */
final class GameMover {
  /** All of the game that the app copied: its folder with the data, its program, and the player's mods. */
  private static final String[] PARTS = {"Data", PcVersion.PROGRAM, "mods"};
  private static final long SPACE_TO_LEAVE = 200L << 20;
  private static final long STEP_SHOWN = 8 << 20;

  private final File from;
  private final File to;
  private final GameFiles.Progress progress;
  private final byte[] block = new byte[1 << 20];
  private final List<File> files = new ArrayList<>();
  private long bytesDone;
  private long bytesInAll;
  private long bytesShown;

  private GameMover(File from, File to, GameFiles.Progress progress) {
    this.from = from;
    this.to = to;
    this.progress = progress;
  }

  static long size(File folder) {
    long size = 0;
    for (File file : filesIn(folder)) {
      size += file.length();
    }
    return size;
  }

  /** The originals stay until clear, so that breaking it off does no harm. */
  static void copy(File from, File to, GameFiles.Progress progress) throws IOException {
    new GameMover(from, to, progress).copyAll();
  }

  /** Deletes the game's files in a folder. */
  static void clear(File folder) {
    for (String part : PARTS) {
      SafeFiles.wipe(new File(folder, part));
    }
  }

  private static List<File> filesIn(File folder) {
    List<File> found = new ArrayList<>();
    for (String part : PARTS) {
      addFiles(new File(folder, part), found);
    }
    return found;
  }

  private static void addFiles(File file, List<File> found) {
    File[] inside = file.listFiles();
    if (inside != null) {
      for (File each : inside) {
        addFiles(each, found);
      }
    } else if (file.isFile()) {
      found.add(file);
    }
  }

  private void copyAll() throws IOException {
    files.addAll(filesIn(from));
    bytesInAll = size(from);
    clear(to); // (what is left of a time that was broken off)
    if (to.getUsableSpace() < bytesInAll + SPACE_TO_LEAVE) {
      throw new IOException(Words.say("there is not enough free space there."));
    }
    try {
      for (File file : files) {
        copy(file);
      }
    } catch (IOException e) {
      clear(to);
      throw e;
    }
  }

  private void copy(File file) throws IOException {
    String name = file.getPath().substring(from.getPath().length() + 1);
    File copy = new File(to, name);
    copy.getParentFile().mkdirs();
    CRC32 read = new CRC32();
    try (InputStream in = new CheckedInputStream(new FileInputStream(file), read);
        OutputStream out = new FileOutputStream(copy)) {
      int count;
      while ((count = in.read(block)) > 0) {
        out.write(block, 0, count);
        bytesDone += count;
        show(name);
      }
    }
    SafeFiles.settle(copy);
    if (copy.length() != file.length() || checksum(copy) != read.getValue()) {
      throw new IOException(name);
    }
  }

  /** A worn card can say that all is written when it isn't. */
  private long checksum(File file) throws IOException {
    CRC32 sum = new CRC32();
    try (InputStream in = new FileInputStream(file)) {
      int count;
      while ((count = in.read(block)) > 0) {
        sum.update(block, 0, count);
      }
    }
    return sum.getValue();
  }

  private void show(String name) {
    if (bytesDone - bytesShown >= STEP_SHOWN || bytesDone == bytesInAll) {
      bytesShown = bytesDone;
      progress.at(name, bytesDone, bytesInAll);
    }
  }
}
