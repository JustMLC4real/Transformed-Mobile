package nl.sasrt.menu;

import android.graphics.Canvas;
import android.view.DisplayCutout;
import android.view.MotionEvent;

/**
 * Where the start screen's things are. Everything is laid out in units of a 720th of the screen's height; on a screen
 * narrower than 16 : 9, such as a tablet's, of a 1280th of its width, with what is left above and below.
 */
final class MenuLayout {
  static final float HEIGHT = 720;
  private static final float LEAST_WIDTH = 1280;
  private static final float MARGIN = 64;
  private static final float MARGIN_BESIDE_CUTOUT = 24;

  /** The screen stands upright, and the picture lies on it (Lying). */
  private boolean isTurned;
  private int screenWidth;
  /** How many of the screen's pixels a unit is; 0 as long as there is no size. */
  float unit;
  /** How wide the screen is, and how much there is above (and below) the 720 units. */
  float width;
  float above;
  /** Between these the pages have their things. */
  float left;
  float right;

  void resize(int newWidth, int newHeight) {
    screenWidth = newWidth;
    isTurned = newHeight > newWidth;
    int longSide = Math.max(newWidth, newHeight);
    int shortSide = Math.min(newWidth, newHeight);
    unit = Math.min(shortSide / HEIGHT, longSide / LEAST_WIDTH);
    if (unit == 0) {
      return;
    }
    width = longSide / unit;
    above = (shortSide / unit - HEIGHT) / 2;
  }

  /** Keeps the pages' things away from the screen's cutout for the camera, if any. */
  void keepClearOf(DisplayCutout cutout) {
    int first = 0;
    int second = 0;
    if (cutout != null) {
      first = isTurned ? cutout.getSafeInsetTop() : cutout.getSafeInsetLeft();
      second = isTurned ? cutout.getSafeInsetBottom() : cutout.getSafeInsetRight();
    }
    left = margin(first);
    right = width - margin(second);
  }

  private float margin(int inset) {
    return Math.max(MARGIN, inset == 0 ? 0 : inset / unit + MARGIN_BESIDE_CUTOUT);
  }

  /** From here on the canvas takes units. */
  void applyTo(Canvas canvas) {
    if (isTurned) {
      canvas.translate(screenWidth, 0);
      canvas.rotate(90);
    }
    canvas.scale(unit, unit);
    canvas.translate(0, above);
  }

  /** The keyboard then lies over the right of the picture, and else over what is below. */
  boolean isTurned() {
    return isTurned;
  }

  float x(MotionEvent event) {
    return x(event, 0);
  }

  float y(MotionEvent event) {
    return y(event, 0);
  }

  /** Of one of several fingers. */
  float x(MotionEvent event, int finger) {
    return (isTurned ? event.getY(finger) : event.getX(finger)) / unit;
  }

  float y(MotionEvent event, int finger) {
    return (isTurned ? screenWidth - event.getX(finger) : event.getY(finger)) / unit - above;
  }

  /** How fast the page moves up, in units, when a finger moves so fast over the screen. */
  float speedUp(float speedX, float speedY) {
    return (isTurned ? speedX : -speedY) / unit;
  }
}
