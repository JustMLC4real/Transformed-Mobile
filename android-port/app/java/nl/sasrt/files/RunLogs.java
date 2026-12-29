package nl.sasrt.files;

import android.util.Log;
import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import nl.sasrt.chip.ChipTest;

/**
 * What the game wrote down of its starts. Each start begins a new run.log; the one before it is kept, and so is that of
 * the last device test, as a player who tells about a crash has often started the game again since.
 */
public final class RunLogs {
  private static final String LAST = "run.log";
  private static final String BEFORE = "run_before.log";
  private static final String TEST = "run_test.log";
  private static final String DRIVER = "Found device: ";

  private final File folder;

  public RunLogs(File folder) {
    this.folder = folder;
  }

  /** Before a start; testMark: what the first line, with the options, has for a device test. */
  public void keepLast(String testMark) throws IOException {
    File last = new File(folder, LAST);
    if (last.length() > 0) {
      last.renameTo(new File(folder, firstLine(last).contains(testMark) ? TEST : BEFORE));
    }
  }

  private static String firstLine(File log) throws IOException {
    try (BufferedReader reader =
             new BufferedReader(new InputStreamReader(new FileInputStream(log), StandardCharsets.UTF_8))) {
      String line = reader.readLine();
      return line == null ? "" : line;
    }
  }

  public boolean areThere() {
    return new File(folder, LAST).length() > 0;
  }

  /** The graphics chip and its driver, as DXVK names them in the last start that got that far, or "". */
  public String driver() {
    for (String name : new String[] {LAST, BEFORE, TEST}) {
      File log = new File(folder, name);
      if (log.length() == 0) {
        continue;
      }
      try (BufferedReader reader =
               new BufferedReader(new InputStreamReader(new FileInputStream(log), StandardCharsets.UTF_8))) {
        String line;
        while ((line = reader.readLine()) != null) {
          int found = line.indexOf(DRIVER);
          if (found >= 0) {
            return line.substring(found + DRIVER.length()).trim();
          }
        }
      } catch (IOException e) {
        Log.i("sasrt", "the driver in " + name + ": " + e);
      }
    }
    return "";
  }

  /** The last line with this text in the log of the last start, or "". */
  public String lastLine(String text) {
    String found = "";
    try (BufferedReader reader = new BufferedReader(
             new InputStreamReader(new FileInputStream(new File(folder, LAST)), StandardCharsets.UTF_8))) {
      String line;
      while ((line = reader.readLine()) != null) {
        found = line.contains(text) ? line : found;
      }
    } catch (IOException e) {
      Log.i("sasrt", "the last log: " + e);
    }
    return found;
  }

  /** All of them in one, the last start at the end. */
  public byte[] together() throws IOException {
    ByteArrayOutputStream all = new ByteArrayOutputStream();
    add(all, "the test of the graphics chip", ChipTest.REPORT);
    add(all, "the last device test before the last start", TEST);
    add(all, "the start before the last", BEFORE);
    add(all, "the last start", LAST);
    return all.toByteArray();
  }

  private void add(ByteArrayOutputStream all, String title, String name) throws IOException {
    File log = new File(folder, name);
    if (log.length() > 0) {
      String end = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.ROOT).format(new Date(log.lastModified()));
      all.write(("\n==== " + title + ", until " + end + "\n").getBytes(StandardCharsets.UTF_8));
      all.write(Files.readAllBytes(log.toPath()));
    }
  }
}
