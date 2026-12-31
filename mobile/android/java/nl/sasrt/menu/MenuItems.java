package nl.sasrt.menu;

import android.graphics.RectF;
import java.util.ArrayList;
import java.util.List;

/**
 * What can be pressed on the page that is shown, and which of it is pressed or aimed at. The pages tell their items
 * anew with every picture that is drawn.
 */
final class MenuItems {
  private static final float FIRST_OF_ALL = 1e4f;

  private List<MenuItem> items = new ArrayList<>();
  /** Those of the picture before this one: what is pressed now was pressed there. */
  private List<MenuItem> previous = new ArrayList<>();
  /** What a finger is on, or null. */
  MenuItem pressed;
  /** The number of the item that a pad or the keys are at. */
  int focus;
  /** Whether the player uses a pad or keys, and not the screen. */
  boolean usesPad;
  /** The help of what was touched last: it stays at the bottom. */
  String keptHelp;

  void startPicture() {
    previous = items;
    items = new ArrayList<>();
  }

  /** Forgets this picture's items so far: a question over the page takes all presses. */
  void coverAll() {
    items = new ArrayList<>();
  }

  MenuItem add(float left, float top, float right, float bottom, String help, Runnable action) {
    MenuItem item = new MenuItem(items.size(), help, action);
    item.area.set(left, top, right, bottom);
    items.add(item);
    return item;
  }

  int count() {
    return items.size();
  }

  MenuItem get(int index) {
    return items.get(index);
  }

  void keepFocusOnAnItem() {
    if (focus >= items.size()) {
      focus = Math.max(0, items.size() - 1);
    }
  }

  /** Whether a finger is on it. */
  boolean isDown(MenuItem item) {
    if (pressed == null) {
      return false;
    }
    boolean wasPressed = item.index < previous.size() && previous.get(item.index) == pressed;
    return wasPressed || item.area.equals(pressed.area);
  }

  /** Whether a pad or the keys are at it. */
  boolean isAimed(MenuItem item) {
    return usesPad && focus == item.index;
  }

  /** The item at this place, or null. The list hides what is scrolled out of it. */
  MenuItem at(float x, float y, RectF list) {
    for (int i = items.size() - 1; i >= 0; i--) {
      MenuItem item = items.get(i);
      if (item.area.contains(x, y) && (!item.isInList || list.contains(x, y))) {
        return item;
      }
    }
    return null;
  }

  /** So that a pad goes on from what was touched. */
  void focusOn(MenuItem touched) {
    for (MenuItem item : items) {
      if (item.area.equals(touched.area)) {
        focus = item.index;
      }
    }
  }

  /** Whether a pad is in the page's panel. */
  boolean isInPanel() {
    return usesPad && !items.isEmpty() && focused().isInPanel;
  }

  /** The one that the pad is at. */
  MenuItem focused() {
    return items.get(Math.min(focus, items.size() - 1));
  }

  /**
   * The nearest item in a direction, of which one is 0 and the other 1 or -1, on this side of the panel's edge; or null.
   * From an item to one that lies on it, such as the arrows on a picture, goes before all that is beside it.
   */
  MenuItem nearest(int directionX, int directionY) {
    MenuItem focused = focused();
    RectF from = focused.area;
    MenuItem nearest = null;
    float least = 1e9f;
    for (MenuItem item : items) {
      boolean isAround = item.area.contains(from.centerX(), from.centerY());
      if (item == focused || item.isInPanel != focused.isInPanel || isAround && item.isBackdrop) {
        continue;
      }
      RectF to = item.area;
      float ahead;
      float beside;
      boolean isBeyond; // not over or under it, but only wider
      if (directionX != 0) {
        ahead = directionX * (to.centerX() - from.centerX());
        beside = Math.max(0, Math.max(to.top - from.bottom, from.top - to.bottom));
        isBeyond = directionX > 0 ? to.left > from.centerX() : to.right < from.centerX();
      } else {
        ahead = directionY * (to.centerY() - from.centerY());
        beside = Math.max(0, Math.max(to.left - from.right, from.left - to.right));
        isBeyond = directionY > 0 ? to.top > from.centerY() : to.bottom < from.centerY();
      }
      boolean isOnIt = from.contains(to.centerX(), to.centerY());
      float distance = ahead + beside * 3 - (isOnIt ? FIRST_OF_ALL : 0);
      if (ahead > 0 && (isBeyond || isAround) && distance < least) {
        least = distance;
        nearest = item;
      }
    }
    return nearest;
  }
}
