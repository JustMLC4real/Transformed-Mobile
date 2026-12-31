package nl.sasrt.settings;

import static nl.sasrt.common.Words.say;

import android.content.Context;
import android.content.SharedPreferences;
import android.view.InputDevice;
import java.util.Arrays;
import java.util.Locale;
import nl.sasrt.common.PadState;

/**
 * Which buttons of a controller do what in a race, as the player wants it. Each kind of controller has a choice of its
 * own. In the game's menus the buttons stay as they are.
 */
public final class PadChoice {
  // A button is a number: 0 to 15 are XInput's bits, then come the triggers and the ways of the sticks. The game's side
  // (host/windows/pad_buttons.h) has the same order, also of the actions.
  public static final int LEFT_BUMPER = 8;
  public static final int RIGHT_BUMPER = 9;
  public static final int LEFT_TRIGGER = 16;
  public static final int RIGHT_TRIGGER = 17;
  private static final int STICKS = 18;
  private static final int BUTTONS = STICKS + 8;
  /** What the game has for each action. */
  private static final int[] OWN = {RIGHT_TRIGGER, LEFT_TRIGGER, 12, 14, 25, 24, 22, 23, 18, 19, 21, 20, 4};
  public static final int ACTIONS = OWN.length;
  private static final int AS_THE_GAME = -1;

  /** What each button looks like, for those that are there as a picture of an Xbox controller's. */
  public static final String[] PICTURES = {null, null, null, null, "pad_start", "pad_back", null, null, "pad_lb", "pad_rb",
      null, null, "pad_a", "pad_b", "pad_x", "pad_y", "pad_lt", "pad_rt"};

  private static final int SONY = 0x054c;
  private static final float IS_PRESSED = 0.6f;

  private final SharedPreferences store;
  private final String key;
  private final boolean isSony;
  /** What the controller calls itself. */
  public final String name;
  private final int[] chosen = new int[ACTIONS];

  public PadChoice(Context context, InputDevice device) {
    store = context.getSharedPreferences("pads", Context.MODE_PRIVATE);
    int maker = device.getVendorId();
    boolean isKnown = maker != 0 || device.getProductId() != 0;
    key = isKnown ? String.format(Locale.ROOT, "%04x.%04x", maker, device.getProductId()) : device.getName();
    isSony = isSony(device);
    name = device.getName();
    read();
  }

  private static boolean isSony(InputDevice device) {
    return device != null && device.getVendorId() == SONY;
  }

  /** What stands on the button that is A on most controllers. */
  public static String nameOfA(InputDevice device) {
    return isSony(device) ? say("Cross") : "A";
  }

  private void read() {
    String[] kept = store.getString(key, "").split(",");
    for (int i = 0; i < ACTIONS; i++) {
      chosen[i] = kept.length == ACTIONS ? Integer.parseInt(kept[i]) : AS_THE_GAME;
    }
  }

  private void write() {
    SharedPreferences.Editor editor = store.edit();
    if (isChanged()) {
      StringBuilder text = new StringBuilder();
      for (int button : chosen) {
        text.append(text.length() == 0 ? "" : ",").append(button);
      }
      editor.putString(key, text.toString());
    } else {
      editor.remove(key);
    }
    editor.commit(); // (the game, which reads it next, is another process)
  }

  /** For the game: the button of each action, or -1 where it is the game's own. */
  public int[] forGame() {
    return chosen.clone();
  }

  public boolean isChanged(int action) {
    return chosen[action] != AS_THE_GAME;
  }

  public boolean isChanged() {
    for (int i = 0; i < ACTIONS; i++) {
      if (isChanged(i)) {
        return true;
      }
    }
    return false;
  }

  /** By the numbers above. */
  public int button(int action) {
    return isChanged(action) ? chosen[action] : OWN[action];
  }

  /** The action that had this button gets the one that this action had. */
  public void choose(int action, int button) {
    int before = button(action);
    for (int other = 0; other < ACTIONS; other++) {
      if (other != action && button(other) == button) {
        put(other, before);
      }
    }
    put(action, button);
    write();
  }

  private void put(int action, int button) {
    chosen[action] = button == OWN[action] ? AS_THE_GAME : button;
  }

  public void restore() {
    Arrays.fill(chosen, AS_THE_GAME);
    write();
  }

  // ---- which button is pressed

  /** The button that is pressed now and wasn't before; -1: none. */
  public static int newlyPressed(boolean[] before, PadState pad) {
    for (int i = 0; i < BUTTONS; i++) {
      if (isPressed(pad, i) && !before[i]) {
        return i;
      }
    }
    return -1;
  }

  public static boolean[] pressed(PadState pad) {
    boolean[] pressed = new boolean[BUTTONS];
    for (int i = 0; i < BUTTONS; i++) {
      pressed[i] = isPressed(pad, i);
    }
    return pressed;
  }

  private static boolean isPressed(PadState pad, int button) {
    if (button < LEFT_TRIGGER) {
      return (pad.buttons() >> button & 1) != 0;
    }
    if (button < STICKS) {
      return (button == LEFT_TRIGGER ? pad.leftTrigger() : pad.rightTrigger()) > IS_PRESSED;
    }
    float value = new float[] {pad.leftX, pad.leftY, pad.rightX, pad.rightY}[(button - STICKS) / 2];
    return ((button - STICKS) % 2 == 0 ? -value : value) > IS_PRESSED;
  }

  /** Which way a button of the D-pad or of a stick goes: 1 is to the right, 0 neither way. */
  public static int across(int button) {
    return button < 4 ? new int[] {0, 0, -1, 1}[button]
                      : button >= STICKS ? new int[] {-1, 1, 0, 0}[(button - STICKS) % 4] : 0;
  }

  /** 1 is down. */
  public static int down(int button) {
    return button < 4 ? new int[] {-1, 1, 0, 0}[button]
                      : button >= STICKS ? new int[] {0, 0, 1, -1}[(button - STICKS) % 4] : 0;
  }

  // ---- words

  public static String actionName(int action) {
    return say(new String[] {"Accelerate", "Brake and drift", "Use item", "Look back", "Stunt up", "Stunt down", "Stunt left",
        "Stunt right", "Steer left", "Steer right", "Aim or fly up", "Aim or fly down", "Pause"}[action]);
  }

  /** One of PICTURES, or null where a name says more. */
  public String buttonPicture(int action) {
    int button = button(action);
    return isSony || button >= PICTURES.length ? null : PICTURES[button];
  }

  /** As it stands on the controller. */
  public String buttonName(int action) {
    int button = button(action);
    if (button >= STICKS) {
      String[] ways = {"Left stick left", "Left stick right", "Left stick down", "Left stick up", "Right stick left",
          "Right stick right", "Right stick down", "Right stick up"};
      return say(ways[button - STICKS]);
    }
    if (button < 4) {
      return say(new String[] {"D-pad up", "D-pad down", "D-pad left", "D-pad right"}[button]);
    }
    if (isSony && button >= 12 && button < LEFT_TRIGGER) {
      return say(new String[] {"Cross", "Circle", "Square", "Triangle"}[button - 12]);
    }
    String[] others = {"START", "SELECT", "L3", "R3", isSony ? "L1" : "LB", isSony ? "R1" : "RB", "", "", "A", "B", "X", "Y",
        isSony ? "L2" : "LT", isSony ? "R2" : "RT"};
    return others[button - 4];
  }
}
