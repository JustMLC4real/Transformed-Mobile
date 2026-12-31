package nl.sasrt.menu;

import android.content.Context;
import android.graphics.RectF;
import android.widget.OverScroller;

/** How far the page is scrolled: the list of settings, or the credits. In the menu's units. */
final class MenuScroll {
  /** The place of the list on the settings page. */
  final RectF list = new RectF();
  float position;
  float start;
  float end;
  /** Whether a finger is on the screen. */
  boolean isHeld;
  /** How it goes on after a flick, or by the keys. */
  private final OverScroller movement;

  MenuScroll(Context context) {
    movement = new OverScroller(context);
  }

  float clamp(float wanted) {
    return Math.max(start, Math.min(end, wanted));
  }

  void moveTo(float wanted) {
    position = clamp(wanted);
  }

  void stop() {
    movement.abortAnimation();
  }

  /** Whether the player moves it, or it still goes on from that. */
  boolean isMoved() {
    return isHeld || !movement.isFinished();
  }

  /** Goes on with its movement; whether there is one. */
  boolean goOn() {
    if (!movement.computeScrollOffset()) {
      return false;
    }
    moveTo(movement.getCurrY());
    return true;
  }

  void fling(float speed) {
    movement.fling(0, (int) position, 0, (int) speed, 0, 0, (int) start, (int) Math.ceil(end));
  }

  void glide(float by) {
    movement.startScroll(0, (int) position, 0, (int) (clamp(position + by) - position), 220);
  }

  /** Scrolls the list so far that this item is to be seen. */
  void show(MenuItem item) {
    if (item.area.top < list.top + 8) {
      moveTo(position - (list.top + 8 - item.area.top));
    }
    if (item.area.bottom > list.bottom - 8) {
      moveTo(position + item.area.bottom - list.bottom + 8);
    }
  }
}
