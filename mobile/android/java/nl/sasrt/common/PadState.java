package nl.sasrt.common;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

/** What a controller's buttons, triggers and sticks do, as Windows knows them (XInput), out of what Android tells. */
public final class PadState {
  // The buttons, each by its bit.
  private static final int UP = 1;
  private static final int DOWN = 2;
  private static final int LEFT = 4;
  private static final int RIGHT = 8;
  /** The key of each bit; 0 where there is no button. */
  private static final int[] KEYS = {KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT,
      KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_BUTTON_SELECT,
      KeyEvent.KEYCODE_BUTTON_THUMBL, KeyEvent.KEYCODE_BUTTON_THUMBR, KeyEvent.KEYCODE_BUTTON_L1,
      KeyEvent.KEYCODE_BUTTON_R1, 0, 0, KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_BUTTON_X,
      KeyEvent.KEYCODE_BUTTON_Y};

  private static final int[] OWN_TRIGGERS = {MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_BRAKE,
      MotionEvent.AXIS_GAS};
  private static final int[] Z_AND_RZ = {MotionEvent.AXIS_Z, MotionEvent.AXIS_RZ};
  private static final int[] RX_AND_RY = {MotionEvent.AXIS_RX, MotionEvent.AXIS_RY};

  private int keys;
  /** The directions of a pad that tells them as a movement and not as keys. */
  private int hat;
  private float leftDepth;
  private float rightDepth;
  /** The triggers of a pad that has them as buttons. */
  private boolean isLeftDown;
  private boolean isRightDown;
  /** Whether the triggers tell how far they are pressed: then their buttons don't count. */
  private boolean hasDepth;
  /** Which axes are the triggers', for a pad that Android has no layout of; null while that isn't known. */
  private int[] triggers;
  public float leftX;
  public float leftY;
  public float rightX;
  public float rightY;

  public int buttons() {
    return keys | hat;
  }

  public float leftTrigger() {
    return !hasDepth && isLeftDown ? 1 : leftDepth;
  }

  public float rightTrigger() {
    return !hasDepth && isRightDown ? 1 : rightDepth;
  }

  public void letGo() {
    keys = 0;
    hat = 0;
    leftDepth = 0;
    rightDepth = 0;
    isLeftDown = false;
    isRightDown = false;
    hasDepth = false;
    triggers = null;
    leftX = 0;
    leftY = 0;
    rightX = 0;
    rightY = 0;
  }

  /** Whether this is a button of a pad that the game knows. */
  public static boolean isButton(KeyEvent event) {
    return (event.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
        && (bitOf(event.getKeyCode()) >= 0 || event.getKeyCode() == KeyEvent.KEYCODE_BUTTON_L2
            || event.getKeyCode() == KeyEvent.KEYCODE_BUTTON_R2);
  }

  private static int bitOf(int code) {
    for (int bit = 0; bit < KEYS.length; bit++) {
      if (KEYS[bit] != 0 && KEYS[bit] == code) {
        return bit;
      }
    }
    return -1;
  }

  /** Only for what isButton says yes to. */
  public void onKey(KeyEvent event) {
    boolean isDown = event.getAction() == KeyEvent.ACTION_DOWN;
    int code = event.getKeyCode();
    if (code == KeyEvent.KEYCODE_BUTTON_L2) {
      isLeftDown = isDown;
    } else if (code == KeyEvent.KEYCODE_BUTTON_R2) {
      isRightDown = isDown;
    } else if (isDown) {
      keys |= 1 << bitOf(code);
    } else {
      keys &= ~(1 << bitOf(code));
    }
  }

  /** The sticks, the triggers, and the directions of some pads. Up is more for the game, and less for Android. */
  public void onMotion(MotionEvent event) {
    leftX = event.getAxisValue(MotionEvent.AXIS_X);
    leftY = -event.getAxisValue(MotionEvent.AXIS_Y);
    findHiddenTriggers(event);
    int[] stick = triggers == Z_AND_RZ ? RX_AND_RY : Z_AND_RZ;
    rightX = event.getAxisValue(stick[0]);
    rightY = -event.getAxisValue(stick[1]);
    if (triggers == null) {
      leftDepth = Math.max(event.getAxisValue(MotionEvent.AXIS_LTRIGGER), event.getAxisValue(MotionEvent.AXIS_BRAKE));
      rightDepth = Math.max(event.getAxisValue(MotionEvent.AXIS_RTRIGGER), event.getAxisValue(MotionEvent.AXIS_GAS));
    } else {
      leftDepth = depth(event.getAxisValue(triggers[0]));
      rightDepth = depth(event.getAxisValue(triggers[1]));
    }
    hasDepth |= leftDepth > 0 || rightDepth > 0;
    float hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X);
    float hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y);
    hat = (hatY < -0.5f ? UP : 0) | (hatY > 0.5f ? DOWN : 0) | (hatX < -0.5f ? LEFT : 0) | (hatX > 0.5f ? RIGHT : 0);
  }

  /**
   * Android calls the axes of the triggers as it does a stick's when it has no layout of the pad. One pad has the right
   * stick on Z and RZ and the triggers on RX and RY, another the other way around. The first that is heard of a trigger
   * is that it is hardly pressed, which is -1; of a stick that it is about in the middle.
   */
  private void findHiddenTriggers(MotionEvent event) {
    InputDevice device = event.getDevice();
    if (triggers != null || device == null || hasAny(device, OWN_TRIGGERS) || !hasAll(device, Z_AND_RZ)
        || !hasAll(device, RX_AND_RY)) {
      return;
    }
    float z = firstOf(event, Z_AND_RZ);
    float rx = firstOf(event, RX_AND_RY);
    if (z < -0.5f || rx != 0 && rx >= -0.5f) {
      triggers = Z_AND_RZ;
    } else if (rx < -0.5f || z != 0) {
      triggers = RX_AND_RY;
    }
  }

  private static boolean hasAny(InputDevice device, int[] axes) {
    for (int axis : axes) {
      if (device.getMotionRange(axis) != null) {
        return true;
      }
    }
    return false;
  }

  private static boolean hasAll(InputDevice device, int[] axes) {
    for (int axis : axes) {
      if (device.getMotionRange(axis) == null) {
        return false;
      }
    }
    return true;
  }

  /** The lowest that the event starts with on two axes; 0 when nothing was heard of them yet. */
  private static float firstOf(MotionEvent event, int[] axes) {
    boolean hasPast = event.getHistorySize() > 0;
    float first = hasPast ? event.getHistoricalAxisValue(axes[0], 0) : event.getAxisValue(axes[0]);
    float second = hasPast ? event.getHistoricalAxisValue(axes[1], 0) : event.getAxisValue(axes[1]);
    return first == 0 ? second : second == 0 ? first : Math.min(first, second);
  }

  /** How far a trigger is pressed whose axis goes from -1 to 1; exactly 0 is that nothing was heard of it yet. */
  private static float depth(float value) {
    return value == 0 ? 0 : (value + 1) / 2;
  }
}
