package nl.sasrt.menu;

import android.graphics.Canvas;
import android.graphics.Color;
import nl.sasrt.common.Words;
import nl.sasrt.settings.Options;

/** One of the start screen's pages. It is drawn anew for every picture, and then tells what can be pressed on it. */
abstract class MenuPage {
  /** How high the letters on a button are, and what is left beside them. */
  protected static final float LABEL = 17;
  protected static final float BESIDE_LABEL = 28;

  protected final MenuView menu;
  protected final MenuLayout layout;
  protected final MenuPainter painter;
  protected final MenuItems items;
  protected final MenuStatus status;
  protected final Options options;

  MenuPage(MenuView menu) {
    this.menu = menu;
    layout = menu.layout;
    painter = menu.painter;
    items = menu.items;
    status = menu.status;
    options = menu.options;
  }

  abstract void draw(Canvas canvas);

  /** The item whose help is shown when nothing is pressed, and that a pad begins at. */
  int mainItem() {
    return 0;
  }

  protected static String say(String english, Object... with) {
    return Words.say(english, with);
  }

  /** A button with a text. One that is lit is what the player most likely wants. */
  protected void button(Canvas canvas, float left, float top, float right, float bottom, String label, boolean isLit,
      String help, Runnable action) {
    button(canvas, left, top, right, bottom, label, LABEL, isLit, help, action);
  }

  /** The same, with letters of another height: buttons that belong together can have them alike. */
  protected void button(Canvas canvas, float left, float top, float right, float bottom, String label, float high,
      boolean isLit, String help, Runnable action) {
    MenuItem item = items.add(left, top, right, bottom, help, action);
    painter.drawButton(canvas, item.area, isLit, items.isDown(item));
    if (items.isAimed(item) || isLit && !items.usesPad) {
      painter.drawEdge(canvas, item.area);
    }
    painter.drawFitted(canvas, painter.bold, label, (left + right) / 2, (top + bottom) / 2 + high * .38f, high,
        right - left - BESIDE_LABEL, Letters.ROUND_X, Color.WHITE);
  }

  /** A setting as a button: its name, and in a bar what it is now. A press goes to the next. */
  protected void choice(Canvas canvas, float left, float top, float right, float bottom, String name, String value,
      float valueWide, String help, Runnable action) {
    MenuItem item = items.add(left, top, right, bottom, help, action);
    painter.drawButton(canvas, item.area, false, items.isDown(item));
    if (items.isAimed(item)) {
      painter.drawEdge(canvas, item.area);
    }
    float valueLeft = right - 8 - valueWide;
    float y = (top + bottom) / 2 + 6;
    painter.drawValue(canvas, valueLeft, top + 7, right - 8, bottom - 7);
    painter.drawFitted(canvas, painter.bold, name, left + 18, y, 15, valueLeft - left - 30, Letters.FROM_X, Color.WHITE);
    painter.drawFitted(
        canvas, painter.din, value, (valueLeft + right - 8) / 2, y, 16, valueWide - 16, Letters.ROUND_X, Color.WHITE);
  }

  /** What a level is for. */
  protected static String aboutLevel(int level) {
    return say(new String[] {"The fastest one: a coarse picture, the cars without shadows. For devices on which Low is too slow",
        "For lighter devices, or to play as long as possible on one charge",
        "Stays smooth, even when the device gets hot", "Native resolution, with the PC version's graphics",
        "Everything at its best. Only for the fastest devices"}[level]);
  }
}
