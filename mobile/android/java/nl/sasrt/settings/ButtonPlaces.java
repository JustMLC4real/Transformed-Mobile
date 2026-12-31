package nl.sasrt.settings;

import static nl.sasrt.common.Words.say;

import android.content.Context;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * Where the touch buttons of one of the layouts are: their own places, and what the player made of them
 * (ButtonPage), which is kept in a file.
 */
public final class ButtonPlaces {
  // As the game numbers them (TouchEdits.h).
  public static final int WHEEL = 0;
  private static final int LOOK_BACK = 5;
  private static final int BUTTONS = 6;
  /** Their pictures (Art.touchButtons). */
  private static final String[] PICTURES = {"wheel", "drift", "item", "pause", "stunt", "lookback"};

  private static final int LEFT = -1;
  private static final int MIDDLE = 0;
  private static final int RIGHT = 1;

  /** Where a button hangs, in heights of the 16:9 area: from the sides of the screen to its middle, and how large. */
  private static final class Own {
    final int side;
    final boolean isBottom;
    final float x;
    final float y;
    final float size;

    Own(int side, boolean isBottom, float x, float y, float size) {
      this.side = side;
      this.isBottom = isBottom;
      this.x = x;
      this.y = y;
      this.size = size;
    }
  }

  /** As in the game's TouchLayout.h. */
  private static final Own[] MOBILE = {new Own(LEFT, true, .211f, .172f, .3453f), new Own(RIGHT, true, .2f, .178f, .3453f),
      new Own(RIGHT, true, .414f, .3193f, .1876f), new Own(RIGHT, false, .0987f, .0926f, .1773f)};
  /** The same when the player steers by tilting the device; the wheel isn't there. */
  private static final Own[] TILT = {MOBILE[WHEEL], MOBILE[1], new Own(LEFT, true, .1411f, .1958f, .1876f), MOBILE[3]};
  /** Read from the game, which has them in its own files (hudsetup.zml, and the pictures in hud_elements). */
  private static final Own[] WINDOWS = {new Own(LEFT, true, .182f, .2069f, .2569f),
      new Own(RIGHT, true, .1181f, .1467f, .1278f), new Own(RIGHT, true, .2421f, .1467f, .1278f),
      new Own(MIDDLE, true, .0016f, .0486f, .1069f), new Own(RIGHT, true, .1106f, .2665f, .1176f),
      new Own(RIGHT, true, .2204f, .2583f, .1069f)};
  /** Its item button is two when tilting, to throw forward and back; the other one goes along with this one. */
  private static final Own[] WINDOWS_TILT = {WINDOWS[WHEEL], WINDOWS[1], new Own(LEFT, true, .1112f, .2407f, .1278f),
      WINDOWS[3], WINDOWS[4], WINDOWS[LOOK_BACK]};
  private static final float ASPECT = 16 / 9f; // of the area in which the changes are counted
  private static final String WHEEL_STAYS = "wheelstays";
  private static final String WHEEL_COMES = "wheelcomes";
  private static final String LOOKS_BACK = "looksback";

  private final File file;
  public final boolean isWindows;
  public final boolean isTilt;
  /** From the button's own place, in widths and heights of the 16:9 area. */
  private final float[] across = new float[BUTTONS];
  private final float[] down = new float[BUTTONS];
  /** 1: its own size. */
  public final float[] size = new float[BUTTONS];
  /** The wheel doesn't come to the thumb. By itself it does in the mobile layout, and not in the Windows layout. */
  public boolean wheelStays;
  /** Of the Windows layout: it has its button to look back. */
  public boolean looksBack;

  public ButtonPlaces(Context context, boolean isWindows, boolean isTilt) {
    this.isWindows = isWindows;
    this.isTilt = isTilt;
    file = new File(context.getFilesDir(),
        isTilt ? "buttons_tilt.txt" : isWindows ? "buttons_windows.txt" : "buttons_mobile.txt");
    restore();
    try {
      if (file.exists()) {
        read(Files.readAllLines(file.toPath()));
      }
    } catch (IOException | IllegalArgumentException e) {
      Log.w("sasrt", "the buttons' places: " + e);
      restore();
    }
  }

  // ---- on a screen, in any measure

  /** The first button there is. */
  public int first() {
    return isTilt ? WHEEL + 1 : WHEEL;
  }

  /** And after which number they end now. */
  public int count() {
    return isWindows && !looksBack ? LOOK_BACK : mostCount();
  }

  /** And at most: the last one can be left out. */
  public int mostCount() {
    return own().length;
  }

  private Own[] own() {
    if (isTilt) {
      return isWindows ? WINDOWS_TILT : TILT;
    }
    return isWindows ? WINDOWS : MOBILE;
  }

  private static float areaHeight(float width, float height) {
    return Math.min(height, width / ASPECT);
  }

  public float x(int button, float width, float height) {
    Own own = own()[button];
    float high = areaHeight(width, height);
    float from = own.side == LEFT ? 0 : own.side == MIDDLE ? width / 2 : width;
    return from + (own.side == RIGHT ? -own.x : own.x) * high + across[button] * high * ASPECT;
  }

  public float y(int button, float width, float height) {
    Own own = own()[button];
    float high = areaHeight(width, height);
    return (own.isBottom ? height - own.y * high : own.y * high) + down[button] * high;
  }

  /** How large its picture is. */
  public float pictureSize(int button, float width, float height) {
    return own()[button].size * size[button] * areaHeight(width, height);
  }

  /** Of the ring round it: the pictures have a rim that is empty but for its glow. */
  public float radius(int button, float width, float height) {
    return pictureSize(button, width, height) / 2 * (isWindows ? .92f : .85f);
  }

  public void move(int button, float byX, float byY, float width, float height) {
    float high = areaHeight(width, height);
    across[button] += byX / (high * ASPECT);
    down[button] += byY / high;
  }

  public static String picture(int button) {
    return PICTURES[button];
  }

  // ---- what the player changed

  private void read(List<String> lines) {
    for (String line : lines) {
      if (line.equals(WHEEL_STAYS) || line.equals(WHEEL_COMES)) {
        wheelStays = line.equals(WHEEL_STAYS);
        continue;
      }
      if (line.equals(LOOKS_BACK)) {
        looksBack = true;
        continue;
      }
      String[] parts = line.split(":");
      int button = Integer.parseInt(parts[0]);
      if (button >= 0 && button < BUTTONS && parts.length == 4) {
        across[button] = Float.parseFloat(parts[1]);
        down[button] = Float.parseFloat(parts[2]);
        size[button] = Float.parseFloat(parts[3]);
      }
    }
  }

  public void restore() {
    Arrays.fill(across, 0);
    Arrays.fill(down, 0);
    Arrays.fill(size, 1);
    wheelStays = isWindows;
    looksBack = false;
  }

  private boolean isChanged(int button) {
    return across[button] != 0 || down[button] != 0 || size[button] != 1;
  }

  private boolean isWheelChanged() {
    return wheelStays != isWindows;
  }

  /** Whether the player changed anything. */
  boolean isChanged() {
    for (int i = 0; i < BUTTONS; i++) {
      if (isChanged(i)) {
        return true;
      }
    }
    return isWheelChanged() || looksBack;
  }

  /** "button:across:down:size" of each that was changed. */
  private String text(String separator) {
    StringBuilder text = new StringBuilder();
    for (int i = 0; i < BUTTONS; i++) {
      if (isChanged(i)) {
        text.append(text.length() == 0 ? "" : separator)
            .append(String.format(Locale.ROOT, "%d:%.4f:%.4f:%.3f", i, across[i], down[i], size[i]));
      }
    }
    return text.toString();
  }

  public void save() {
    String text = text("\n") + (isWheelChanged() ? "\n" + (wheelStays ? WHEEL_STAYS : WHEEL_COMES) : "")
        + (looksBack ? "\n" + LOOKS_BACK : "");
    try {
      if (isChanged()) {
        Files.write(file.toPath(), text.trim().getBytes());
      } else {
        file.delete();
      }
    } catch (IOException e) {
      Log.w("sasrt", "the buttons' places: " + e);
    }
  }

  /** For the game; ends with a space when there is anything. */
  String environment() {
    String places = text(";");
    return (places.isEmpty() ? "" : "SART_BUTTONS=" + places + " ")
        + (isWheelChanged() ? "SART_WHEELSTAYS=" + (wheelStays ? 1 : 0) + " " : "")
        + (looksBack ? "SART_LOOKBACK=1 " : "");
  }

  public String name(int button) {
    return say(new String[] {"Steering wheel", isWindows ? "Drift" : "Drift and stunts", "Item", "Pause", "Stunts", "Look back"}[button]);
  }
}
