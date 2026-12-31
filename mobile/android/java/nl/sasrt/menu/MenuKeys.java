package nl.sasrt.menu;

import android.view.KeyEvent;
import nl.sasrt.sound.Sound;

/** The start screen with a pad or a keyboard: from item to item, and pressing them. */
final class MenuKeys {
  /** How far a press scrolls the credits. */
  private static final float CREDITS_STEP = 190;

  private final MenuView menu;
  private final MenuItems items;

  MenuKeys(MenuView menu) {
    this.menu = menu;
    items = menu.items;
  }

  /** Whether the key means something here. */
  boolean onKeyDown(int code, KeyEvent event) {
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
