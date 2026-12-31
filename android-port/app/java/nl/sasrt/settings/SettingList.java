package nl.sasrt.settings;

import android.graphics.Point;
import android.view.Display;
import java.util.TreeSet;
import nl.sasrt.common.Words;

/** All settings of the picture that a level has, in the order in which they are shown. */
public final class SettingList {
  /** The place of these three in the list. */
  public static final int RESOLUTION = 0;
  public static final int FRAME_RATE = 1;
  static final int MODELS = 9;
  static final int MOTION_BLUR = 12;
  /** Of the game's levels, 0 to 4, the one that blurs as far as the original. */
  static final int FULL_BLUR = 3;

  private static final int[] USUAL_FAST_RATES = {90, 120, 144};
  private static final int[] RESOLUTIONS = {25, 35, 50, 60, 70, 75, 85, 100};
  /** Milliseconds for a frame of the races that the costs were measured in, at the High level. */
  private static final double FRAME_TIME = 19.16;

  static Setting[] forScreen(Display display) {
    int[] rates = frameRates(display);
    int[] offOn = {0, 1};
    String[] offOnLabels = {say("Off"), say("On")};
    return new Setting[] {
        new Setting("scene", "SASRT_SCENE", say("Resolution"),
            say("How sharp the 3D world is. Buttons and texts always stay at full resolution."), RESOLUTIONS,
            resolutionLabels(display), null),
        new Setting("rate", "SART_FRAMECAP", say("Frames a second"),
            say("30 is steadier on a slow device and saves battery. More than 60 is smoother, but takes far more of it."), rates,
            texts(rates), null),
        new Setting("shadow", "SART_SHADOWLEVEL", say("Shadows"), say("How sharp the shadows are drawn. Track only: none of the cars."),
            new int[] {-1, 0, 1, 2, 3},
            new String[] {say("Track only"), say("Low"), say("Medium"), say("High"), say("Very high")},
            milliseconds(-1.7, -.2, -.15, 0, .7)),
        new Setting("edges", "SART_SHADOWQUALITY", say("Shadow edges"), say("How smooth the edges of shadows are."),
            new int[] {1, 2}, new String[] {say("Normal"), say("Extra soft")}, milliseconds(0, .2)),
        new Setting("light", "SART_LIGHTLEVEL", say("Lighting"),
            say("Simple leaves out the shine that the light gives the road and the cars."), offOn,
            new String[] {say("Simple"), say("Full")}, milliseconds(0, 0)),
        new Setting("occlusion", "SART_AMBIENTOCCLUSION", say("Ambient occlusion"),
            say("Soft shade in corners and under cars. Fine and Finest cost a lot."), new int[] {0, 1, 2, 3},
            new String[] {say("Off"), say("Normal"), say("Fine"), say("Finest")}, milliseconds(-1.9, 0, 6.9, 21.6)),
        new Setting("antialias", "SART_ANTIALIAS", say("Smooth edges"), say("Takes the steps off edges (FXAA)."), offOn,
            offOnLabels, milliseconds(0, 0)),
        new Setting("filter", "SART_TEXTUREFILTER", say("Texture filter"), say("Keeps the road sharp in the distance."),
            new int[] {0, 1, 2, 3, 4}, new String[] {say("Off"), "2x", "4x", "8x", "16x"},
            milliseconds(-.3, -.2, 0, .4, .9)),
        new Setting("texture", "SART_TEXTURELEVEL", say("Textures"),
            say("Lower saves memory, but makes everything blurrier."), new int[] {0, 1, 2},
            new String[] {say("Low"), say("Medium"), say("Full")}, milliseconds(0, 0, 0)),
        new Setting("model", "SART_MODELLEVEL", say("Detailed cars"), say("How many cars get their detailed model."),
            new int[] {-1, 0, 1, 2}, new String[] {say("None"), say("Few"), say("Normal"), say("All")},
            milliseconds(-1, -1, 0, 0)),
        new Setting("water", "SART_WATERLEVEL", say("Water"), say("How fine the waves are."), new int[] {0, 1, 2, 3},
            new String[] {say("Low"), say("Medium"), say("High"), say("Very high")}, milliseconds(0, 0, 0, 0)),
        new Setting("reflections", "SART_REFLECTIONS", say("Water reflections"),
            say("The scenery and the cars show in the water."), offOn, offOnLabels, milliseconds(0, .75)),
        new Setting("blur", "SART_MOTIONBLUR", say("Motion blur"), say("Blurs the picture at high speed."),
            new int[] {0, FULL_BLUR}, offOnLabels, milliseconds(0, 0)),
    };
  }

  /** Every level as it comes: a value for each setting, in the order of the list. */
  static int[][] levels() {
    // Very low is for chips such as the Mali-G52, which have trouble with every pixel: all is off that costs something.
    // Only what makes a race measurably faster is lower in Low: smaller shadows, no FXAA and a lesser texture filter
    // gain next to nothing, so they stay.
    // clang-format off
    return new int[][] {
        // resolution, frames, shadows, edges, light, occlusion, FXAA, filter, textures, models, water, reflections, blur
        { 35, 60, -1, 1, 0, 0, 0, 0, 1, -1, 0, 0, 0},
        { 60, 60, 2, 1, 1, 0, 1, 2, 2, 0, 2, 0, 0},
        { 75, 60, 2, 1, 1, 1, 1, 2, 2, 1, 2, 0, 0},
        {100, 60, 2, 1, 1, 1, 1, 2, 2, 1, 2, 0, 0},
        {100, 60, 3, 2, 1, 2, 1, 4, 2, 2, 3, 1, 0},
    };
    // clang-format on
  }

  /**
   * 30, 60, each faster rate that the screen has a mode for, and the usual ones that go evenly into such a mode, as 120
   * does into 240. GameActivity.holdScreenRate picks the mode.
   */
  private static int[] frameRates(Display display) {
    TreeSet<Integer> rates = new TreeSet<>();
    rates.add(30);
    rates.add(60);
    for (Display.Mode mode : display.getSupportedModes()) {
      int hertz = Math.round(mode.getRefreshRate());
      if (hertz > 60) {
        rates.add(hertz);
      }
      for (int rate : USUAL_FAST_RATES) {
        if (hertz % rate == 0) {
          rates.add(rate);
        }
      }
    }
    return rates.stream().mapToInt(Integer::intValue).toArray();
  }

  private static String[] resolutionLabels(Display display) {
    Point size = new Point();
    display.getRealSize(size);
    int width = Math.max(size.x, size.y);
    int height = Math.min(size.x, size.y);
    String[] labels = new String[RESOLUTIONS.length];
    for (int i = 0; i < labels.length; i++) {
      int percent = RESOLUTIONS[i];
      labels[i] = percent == 100 ? say("Native %s", width + "x" + height)
                                 : percent + "%  " + part(width, percent) + "x" + part(height, percent);
    }
    return labels;
  }

  /** The same rounding as the game's (SeWindow_Tasks_Create.cpp, PhoneSceneScale). */
  private static int part(int size, int percent) {
    return (int) Math.floor(size * percent / 400f + 0.5f) * 4;
  }

  private static String[] texts(int[] values) {
    String[] texts = new String[values.length];
    for (int i = 0; i < texts.length; i++) {
      texts[i] = String.valueOf(values[i]);
    }
    return texts;
  }

  /** Costs told in milliseconds more than at the High level, as shares of the frame they were measured with. */
  private static double[] milliseconds(double... costs) {
    double[] shares = new double[costs.length];
    for (int i = 0; i < shares.length; i++) {
      shares[i] = costs[i] / FRAME_TIME;
    }
    return shares;
  }

  private static String say(String english, Object... with) {
    return Words.say(english, with);
  }
}
