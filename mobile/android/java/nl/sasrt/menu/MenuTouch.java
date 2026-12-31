package nl.sasrt.menu;

import android.view.MotionEvent;
import android.view.VelocityTracker;
import nl.sasrt.sound.Sound;

/** Fingers on the start screen: pressing its items, and scrolling the list of settings and the credits. */
final class MenuTouch {
  /** How far a finger has to go before it scrolls. */
  private static final float DRAG_START = 12;
  /** And how far to the side before it moves a slider. */
  private static final float SLIDE_START = 6;

  private final MenuView menu;
  private final MenuItems items;
  private final MenuScroll scroll;
  private VelocityTracker velocity;
  private float startX;
  private float startY;
  private float startPosition;
  private boolean isDragging;
  /** The setting whose slider the finger moves. */
  private MenuItem sliding;

  MenuTouch(MenuView menu) {
    this.menu = menu;
    items = menu.items;
    scroll = menu.scroll;
  }

  void onTouch(MotionEvent event) {
    float x = menu.layout.x(event);
    float y = menu.layout.y(event);
    switch (event.getActionMasked()) {
      case MotionEvent.ACTION_DOWN:
        down(event, x, y);
        break;
      case MotionEvent.ACTION_MOVE:
        move(event, x, y);
        break;
      case MotionEvent.ACTION_UP:
        up(event, x);
        letGo();
        break;
      case MotionEvent.ACTION_CANCEL:
        letGo();
        break;
      default:
        break;
    }
  }

  private void down(MotionEvent event, float x, float y) {
    items.usesPad = false;
    scroll.stop();
    startX = x;
    startY = y;
    startPosition = scroll.position;
    isDragging = false;
    scroll.isHeld = true;
    items.pressed = menu.isResting() ? null : items.at(x, y, scroll.list);
    velocity = VelocityTracker.obtain();
    velocity.addMovement(event);
  }

  private void move(MotionEvent event, float x, float y) {
    if (velocity != null) {
      velocity.addMovement(event);
    }
    MenuItem pressed = items.pressed;
    if (!isDragging && sliding == null && pressed != null && pressed.isOnSlider(startX)
        && Math.abs(x - startX) > SLIDE_START) {
      sliding = pressed;
      items.focusOn(pressed);
      items.keptHelp = pressed.help;
    }
    if (sliding != null) {
      sliding.slideAt(x);
      return;
    }
    if (!isDragging && canScroll() && Math.abs(y - startY) > DRAG_START) {
      isDragging = true;
      items.pressed = null;
    }
    if (isDragging) {
      scroll.moveTo(startPosition + startY - y);
    } else if (items.pressed != null && !items.pressed.area.contains(x, y)) {
      items.pressed = null;
    }
  }

  /** Whether there is something to scroll where the finger came down. */
  private boolean canScroll() {
    if (menu.isAsking()) {
      return false;
    }
    if (menu.page() == MenuView.Page.CREDITS) {
      return true;
    }
    MenuView.Page page = menu.page();
    boolean hasList = page == MenuView.Page.SETTINGS || page == MenuView.Page.PADS || page == MenuView.Page.MODS
        || page == MenuView.Page.MOD;
    return hasList && scroll.end > 0 && scroll.list.contains(startX, startY);
  }

  private void up(MotionEvent event, float x) {
    if (sliding != null) {
      sliding.slid.run();
    } else if (isDragging) {
      velocity.addMovement(event);
      velocity.computeCurrentVelocity(1000);
      scroll.fling(menu.layout.speedUp(velocity.getXVelocity(), velocity.getYVelocity()));
    } else if (items.pressed != null) {
      press(items.pressed, x);
    }
  }

  private void press(MenuItem item, float x) {
    items.focusOn(item);
    items.keptHelp = item.help.isEmpty() ? null : item.help;
    if (item.step != null) { // (only the arrows change something; elsewhere a touch explains it)
      if (x >= item.lowerFrom && x < item.lowerUntil) {
        item.step.accept(-1);
      } else if (x > item.higherFrom) {
        item.step.accept(1);
      } else if (item.isOnSlider(x)) {
        item.slideAt(x);
        item.slid.run();
      } else {
        Sound.make(Sound.NAVIGATE);
      }
    } else if (item.action != null) {
      menu.tick();
      MenuView.Page before = menu.page();
      item.press();
      if (menu.page() != before) {
        items.keptHelp = null;
      }
    }
  }

  private void letGo() {
    items.pressed = null;
    sliding = null;
    scroll.isHeld = false;
    if (velocity != null) {
      velocity.recycle();
      velocity = null;
    }
  }
}
