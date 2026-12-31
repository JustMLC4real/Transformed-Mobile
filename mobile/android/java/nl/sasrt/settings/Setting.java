package nl.sasrt.settings;

/** One thing of the picture that the player can set, with the values it can have. */
public final class Setting {
  /** What it is kept by, and what the game calls it. */
  final String key;
  final String variable;
  public final String name;
  public final String help;
  public final int[] values;
  public final String[] labels;
  /**
   * What each value costs, as the share of a frame's time on the video chip at the High level, measured in races on a
   * warm phone; null when it isn't told that way.
   */
  final double[] cost;

  Setting(String key, String variable, String name, String help, int[] values, String[] labels, double[] cost) {
    this.key = key;
    this.variable = variable;
    this.name = name;
    this.help = help;
    this.values = values;
    this.labels = labels;
    this.cost = cost;
  }

  int indexOf(int value) {
    for (int i = 0; i < values.length; i++) {
      if (values[i] == value) {
        return i;
      }
    }
    return 0;
  }
}
