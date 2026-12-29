package nl.sasrt.chip;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.TreeSet;

/** What one test of the graphics chip found (host/chip/chip_test.cpp). */
final class ChipResult {
  private static final String TRYING = "trying=";
  private static final String DONE = "done";
  /** The test's picture is on the screen, and it waits. */
  private static final String SHOWN = "shown";
  /** Among the pictures: what comes on the screen. */
  static final String SCREEN = "screen";

  /** The pictures that came out wrong, or could not be painted. */
  final TreeSet<String> wrong = new TreeSet<>();
  /** The one that was being painted when it ended; null: it came to its end. */
  String endedAt;
  boolean isShown;
  /** How many pictures it came to. */
  private int painted;

  /** Null: there is nothing yet. */
  static ChipResult read(File file) {
    List<String> lines = new ArrayList<>();
    try {
      lines.addAll(Files.readAllLines(file.toPath()));
    } catch (IOException | RuntimeException e) {
      return null;
    }
    ChipResult result = new ChipResult();
    for (String line : lines) {
      if (line.startsWith(TRYING)) {
        result.endedAt = line.substring(TRYING.length());
      } else if (line.equals(SHOWN)) {
        result.isShown = true;
      } else if (!line.equals(DONE)) {
        int equals = line.indexOf('=');
        result.painted++;
        if (equals < 0 || !line.substring(equals + 1).equals("0")) {
          result.wrong.add(line.substring(0, Math.max(equals, 0)));
        }
      }
    }
    return result;
  }

  /** Nothing right came on the screen. */
  boolean isUnseen() {
    return fails(SCREEN);
  }

  void addScreen(boolean isRight) {
    if (!isRight) {
      wrong.add(SCREEN);
    }
  }

  boolean isDone() {
    return endedAt == null;
  }

  boolean isFine() {
    return isDone() && wrong.isEmpty();
  }

  /**
   * Whether it is better than another: a test that comes to its end above all, then one with less wrong. When something
   * else is wrong instead, the fault has only moved.
   */
  boolean isBetterThan(ChipResult other) {
    if (isDone() != other.isDone()) {
      return isDone();
    }
    if (!isDone() && painted != other.painted) {
      return painted > other.painted;
    }
    return wrong.size() < other.wrong.size() && other.wrong.containsAll(wrong);
  }

  /** Whether this picture is wrong, or was the last one. */
  boolean fails(String picture) {
    return wrong.contains(picture) || picture.equals(endedAt);
  }

  @Override
  public String toString() {
    if (isFine()) {
      return "all right";
    }
    return (wrong.isEmpty() ? "" : "wrong: " + String.join(" ", wrong) + " ") + (isDone() ? "" : "ENDED AT " + endedAt);
  }
}
