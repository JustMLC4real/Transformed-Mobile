package nl.sasrt.settings;

/** Works out of the device's test how many frames a second each level gives, and which level suits the device. */
public final class FrameRates {
  /** How much longer a phone that has become hot takes for a frame than one that runs the test cool. */
  private static final double HOT_GPU = 1.4;
  private static final double HOT_CPU = 1.2;
  /**
   * How much longer a frame takes in the heaviest part of a track than in what the test drives: measured on a
   * Mali-G720, where at Medium the frames in Samba Studios went from 93 to 156 a second. At 60 a second that is a short
   * dip; faster than that it is what one sees all the time, so there it counts.
   */
  private static final double HEAVIEST_PART = 1.6;
  private static final int USUAL_RATE = 60;
  /**
   * What the busiest thread needs with each value of the cars' setting, against None: measured with this test on a
   * MediaTek MT6899.
   */
  private static final double[] MODELS_CPU = {1, 1.2, 1.4, 1.4};
  /** The part of the video chip's work that does not go with the number of pixels. */
  private static final double FIXED = 0.28;
  /** The same on a slow chip, where the pixels are nearly all of it: measured on a Mali-G52, which took 417 ms. */
  private static final double FIXED_WHEN_SLOW = 0.03;
  private static final double SLOW = 100, SLOW_AT_VERY_LOW = 30; // ms
  /** Up to the Very low level, no level gets a resolution under this one by itself. */
  private static final int LEAST_RESOLUTION = 50;

  /** What a frame may take when 60 a second are wanted: a little more than a 60th of a second, for the rounding. */
  private static final double FULL_RATE = 1000 / 59.0; // ms
  /** How far over that a level has to be before the test leaves out those above it. */
  private static final double TOO_SLOW = 1.25;

  /** A difference that a player notices. */
  private static final double NOTICED = 1.1;

  private final Options options;

  FrameRates(Options options) {
    this.options = options;
  }

  /** At a level as it is set. */
  public int at(DeviceTest test, int level, boolean isHot) {
    int[] values = valuesOf(level);
    return rate(test, level, isHot, values[SettingList.RESOLUTION], values);
  }

  /** The test tries no level above one with which the video chip of a cool device takes so many milliseconds. */
  double slowestInTest() {
    return FULL_RATE / HOT_GPU * TOO_SLOW;
  }

  private int[] valuesOf(int level) {
    int[] values = new int[options.settings.length];
    for (int i = 0; i < values.length; i++) {
      values[i] = options.get(level, i);
    }
    return values;
  }

  private int rate(DeviceTest test, int level, boolean isHot, int resolution, int[] values) {
    double gpu = videoChip(test, level, resolution, values) * (isHot ? HOT_GPU : 1);
    double cpu = processor(test, level, values) * (isHot ? HOT_CPU : 1);
    double rate = 1000 / Math.max(gpu, cpu);
    if (rate > USUAL_RATE) {
      rate = Math.max(USUAL_RATE, rate / HEAVIEST_PART);
    }
    return (int) Math.round(Math.min(values[SettingList.FRAME_RATE], rate));
  }

  /**
   * How long the video chip needs for a frame. What was not measured is worked out from the nearest level that was, by
   * what the settings that are different cost.
   */
  private double videoChip(DeviceTest test, int level, int resolution, int[] values) {
    int measured = test.nearest(level);
    int[] then = valuesThen(test, measured);
    double limit = measured == Options.VERY_LOW ? SLOW_AT_VERY_LOW : SLOW;
    double fixed = test.gpu(measured) > limit ? FIXED_WHEN_SLOW : FIXED;
    return test.gpu(measured) * share(fixed, resolution, values) / share(fixed, then[SettingList.RESOLUTION], then);
  }

  private int[] valuesThen(DeviceTest test, int measured) {
    return test.isOld() ? options.defaults[measured] : options.valuesInTest(measured);
  }

  /** How long the busiest thread needs for a frame: more with the cars and the track of the level itself. */
  private double processor(DeviceTest test, int level, int[] values) {
    int measured = test.nearest(level);
    return test.cpu(measured) * modelsShare(values) / modelsShare(valuesThen(test, measured));
  }

  private double modelsShare(int[] values) {
    return MODELS_CPU[options.settings[SettingList.MODELS].indexOf(values[SettingList.MODELS])];
  }

  /** Of what it needs at the High level. */
  private double share(double fixed, int resolution, int[] values) {
    double scale = resolution / 100.0;
    double whole = 1;
    for (int i = 0; i < values.length; i++) {
      Setting setting = options.settings[i];
      if (setting.cost != null) {
        whole += setting.cost[setting.indexOf(values[i])];
      }
    }
    return fixed + (whole - fixed) * scale * scale;
  }

  /**
   * The sharpest resolution for a level as it comes, up to its own, that by the test keeps to its frames a second on a
   * hot phone; where none does, the sharpest that is about as fast as the lowest.
   */
  int bestResolution(DeviceTest test, int level) {
    int[] values = options.defaults[level];
    int[] resolutions = options.settings[SettingList.RESOLUTION].values;
    int least = level == Options.VERY_LOW ? 0 : options.settings[SettingList.RESOLUTION].indexOf(LEAST_RESOLUTION);
    int most = rate(test, level, true, resolutions[least], values);
    int wanted = Math.min(values[SettingList.FRAME_RATE] - 1, most - 1);
    for (int i = resolutions.length - 1; i > least; i--) {
      if (resolutions[i] <= values[SettingList.RESOLUTION] && rate(test, level, true, resolutions[i], values) >= wanted) {
        return resolutions[i];
      }
    }
    return resolutions[least];
  }

  /**
   * The best level that keeps to its frames a second on a hot phone too; when none does, the best one, up to High, that
   * is about as fast as the lowest.
   */
  public int bestLevel(DeviceTest test) {
    int[] values = valuesOf(Options.VERY_LOW);
    values[SettingList.FRAME_RATE] = Math.max(values[SettingList.FRAME_RATE], 60); // (what it can do, not a limit of 30)
    int lowest = rate(test, Options.VERY_LOW, true, values[SettingList.RESOLUTION], values);
    for (int level = Options.LEVELS.length - 1; level > Options.VERY_LOW; level--) {
      if (!test.canHave(level)) {
        continue;
      }
      int rate = at(test, level, true);
      boolean isFull = rate >= Math.min(options.get(level, SettingList.FRAME_RATE), 59);
      if (isFull || level <= Options.HIGH && rate >= Math.min(lowest - 1, lowest / NOTICED)) {
        return level;
      }
    }
    return Options.VERY_LOW;
  }

  /** Whether the processor holds the phone back at every level, so that a lower one would not be faster. */
  public boolean isProcessorBound(DeviceTest test) {
    int[] values = valuesOf(Options.HIGH);
    double gpu = videoChip(test, Options.HIGH, values[SettingList.RESOLUTION], values) * HOT_GPU;
    double cpu = processor(test, Options.HIGH, values) * HOT_CPU;
    boolean isLowerFaster = at(test, Options.VERY_LOW, true) > at(test, Options.HIGH, true) * NOTICED;
    return cpu > FULL_RATE && cpu >= gpu && !isLowerFaster;
  }
}
