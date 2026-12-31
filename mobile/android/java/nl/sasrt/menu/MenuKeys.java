package nl.sasrt.menu;

import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import nl.sasrt.common.PadState;
import nl.sasrt.settings.PadChoice;
import nl.sasrt.sound.Sound;

/** The start screen with a pad or a keyboard: from item to item, and pressing them. */
final class MenuKeys {
  /** How far a press scrolls the credits. */
  private static final float CREDITS_STEP = 190;
  /** How fast the right stick scrolls a text at most, in units a second, and from where on it counts. */
  private static final float STICK_SPEED = 600;
  private static final float STICK_RESTS = .25f;

  private final MenuView menu;
  private final MenuItems items;
  private final PadState pad = new PadState();
  /** What the last key came from. */
  private InputDevice device;

  MenuKeys(MenuView menu) {
    this.menu = menu;
    items = menu.items;
  }

  /** Whether the key means something here. */
  boolean onKeyDown(int code, KeyEvent event) {
    device = event.getDevice();
    if (code == KeyEvent.KEYCODE_BUTTON_B) {
      if (!menu.goBack()) {
        menu.host.leave();
      }
      return true;
    }
    int directionX = direction(code, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT);
    int directionY = direction(code, KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN);
    boolean isPress = code == KeyEvent.KEYCODE_BUTTON_A || code == KeyEvent.KEYCODE_DPAD_CENTER
        || code == KeyEvent.KEYCODE_ENTER || code == KeyEvent.KEYCODE_BUTTON_START;
    if (directionX == 0 && directionY == 0 && !isPress) {
      return false;
    }
    if (menu.isResting()) {
      return true;
    }
    boolean isFirst = !items.usesPad;
    items.usesPad = true;
    if (isPress) {
      press(event);
    } else if (!isFirst) { // the first one only shows where the pad is
      move(directionX, directionY);
    }
    menu.invalidate();
    return true;
  }

  /** The text that a page has beside its items, wherever the pad is on it. */
  void scrollWithStick(MotionEvent event) {
    pad.onMotion(event);
    menu.scroll.hold(menu.isAsking() || Math.abs(pad.rightY) < STICK_RESTS ? 0 : -pad.rightY * STICK_SPEED);
    menu.invalidate();
  }

  /** What is on the button that presses an item. */
  String pressName() {
    return PadChoice.nameOfA(device);
  }

  private static int direction(int code, int back, int further) {
    if (code == back) {
      return -1;
    }
    return code == further ? 1 : 0;
  }

  private void press(KeyEvent event) {
    if (items.count() == 0 || event.getRepeatCount() != 0) {
      return;
    }
    MenuItem item = items.focused();
    if (item.action != null) {
      item.press();
    }
  }

  private void move(int directionX, int directionY) {
    if (menu.page() == MenuView.Page.CREDITS && directionY != 0 && !menu.isAsking()) {
      menu.scroll.glide(directionY * CREDITS_STEP);
      return;
    }
    if (items.count() == 0) {
      return;
    }
    MenuItem item = items.focused();
    if (directionX != 0 && item.step != null) {
      item.step.accept(directionX);
      return;
    }
    MenuItem next = items.nearest(directionX, directionY);
    if (next == null) {
      return;
    }
    items.focus = next.index;
    Sound.make(Sound.NAVIGATE);
    if (next.isInList) {
      menu.scroll.show(next);
    }
  }
}
