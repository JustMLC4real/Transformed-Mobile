package nl.sasrt.settings;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

/**
 * What the device's test measured (host/app/device_test.cpp): how long a frame takes at each level that it came to, in
 * milliseconds. The textures, their filter and the cars were those of the Very low level all the time, as they are chosen while a
 * race is loaded.
 */
public final class DeviceTest {
  private static final String WRONG_PICTURE = "wrong=";
  private static final String RIGHT_PICTURES = "right=1";

  /** For the video chip, and for the processor; 0: this level was not measured. */
  private final double[] gpu = new double[Options.LEVELS.length];
  private final double[] cpu = new double[Options.LEVELS.length];
  /** The game ended while this level was drawn, so it is too much for the device. */
  private int failed = Options.LEVELS.length;
  /** For each number of frames a second the highest level that kept to it while driving. */
  private final TreeMap<Integer, Integer> steady = new TreeMap<>();
  /** Of an app up to version 1.12, whose test knew only the High level, with all that belongs to it. */
  private boolean isOld;

  private DeviceTest() {}

  /** Reads what the game wrote; null when there is no result (yet). */
  static DeviceTest read(File file) {
    DeviceTest test = new DeviceTest();
    try {
      for (String line : Files.readAllLines(file.toPath())) {
        test.take(line.split("="));
      }
    } catch (IOException | RuntimeException e) {
      return null;
    }
    for (int level = 0; level < test.gpu.length; level++) {
      if (test.isMeasured(level)) {
        return test;
      }
    }
    return null;
  }

  private static List<String> lines(File file) {
    try {
      return Files.readAllLines(file.toPath());
    } catch (IOException e) {
      return Collections.emptyList();
    }
  }

  static int wrongPicture(File file) {
    return lines(file)
        .stream()
        .filter(line -> line.startsWith(WRONG_PICTURE))
        .mapToInt(line -> levelOf(line.substring(WRONG_PICTURE.length())))
        .findFirst()
        .orElse(-1);
  }

  static boolean werePicturesRight(File file) {
    return lines(file).contains(RIGHT_PICTURES);
  }

  private void take(String[] line) {
    int level = levelOf(line[0]);
    if (level >= 0) {
      String[] times = line[1].split(",");
      gpu[level] = Double.parseDouble(times[0]);
      cpu[level] = Double.parseDouble(times[1]);
    } else if (line[0].equals("steady")) {
      String[] found = line[1].split(",");
      steady.put(Integer.parseInt(found[0]), levelOf(found[1]));
    } else if (line[0].equals("trying")) {
      failed = levelOf(line[1]);
    } else if (line[0].equals("gpu")) {
      isOld = true;
      gpu[Options.HIGH] = Double.parseDouble(line[1]);
    } else if (line[0].equals("cpu")) {
      cpu[Options.HIGH] = Double.parseDouble(line[1]);
    }
  }

  private static int levelOf(String name) {
    return Arrays.asList(Options.LEVELS).indexOf(name);
  }

  private boolean isMeasured(int level) {
    return gpu[level] > 0 && cpu[level] > 0;
  }

  /** The measured level that tells most about this one: itself, or else the nearest. */
  int nearest(int level) {
    int nearest = -1;
    for (int i = 0; i < gpu.length; i++) {
      if (isMeasured(i) && (nearest < 0 || Math.abs(i - level) < Math.abs(nearest - level))) {
        nearest = i;
      }
    }
    return nearest;
  }

  double gpu(int level) {
    return gpu[level];
  }

  double cpu(int level) {
    return cpu[level];
  }

  /** The most frames a second that this level or a higher one kept to while driving; 0: none, or that was not tried. */
  public int steadyRate(int level) {
    return steady.entrySet()
        .stream()
        .filter(found -> found.getValue() >= level)
        .mapToInt(Map.Entry::getKey)
        .max()
        .orElse(0);
  }

  /** The level at which the game ended, or -1. */
  public int failed() {
    return failed < gpu.length ? failed : -1;
  }

  boolean isOld() {
    return isOld;
  }

  /** Not when the game ended at it, or at a lower one. */
  public boolean canHave(int level) {
    return level < failed;
  }
}
