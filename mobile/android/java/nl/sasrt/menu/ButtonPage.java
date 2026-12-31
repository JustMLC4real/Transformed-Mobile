package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.util.Log;
import android.view.MotionEvent;
import java.io.File;
import java.io.IOException;
import java.util.Locale;
import nl.sasrt.settings.ButtonPlaces;
import nl.sasrt.sound.Sound;

/**
 * The game's touch buttons as they are over a race, but over a picture: the player drags them to where they are to be,
 * and pinches them to make them larger or smaller.
 */
final class ButtonPage extends MenuPage {
  // the row at the top: its buttons, and under them what there is to say
  private static final float TOP = 16;
  private static final float TOP_WINDOWS = 84; // (the pause button of that layout is above it)
  private static final float WIDE = 240;
  private static final float SETTING_WIDE = 350;
  private static final float STATE_WIDE = 84; // of it: whether it is on
  private static final float TALL = 54;
  private static final float GAP = 14;
  private static final float TEXT_WIDE = 700;
  private static final float TEXT_TALL = 40;
  private static final float LEAST_SIZE = .5f;
  private static final float MOST_SIZE = 2;
  private static final float LEAST_PINCH = 30; // how near two fingers count
  private static final float LEAST_TOUCH = 40; // round a small button

  private static final int NONE = -1;

  /** What a finger is on. */
  private enum Held { NOTHING, BUTTON, PINCH, WHEEL, LOOK_BACK, RESET, DONE }

  private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final RectF box = new RectF();
  private ButtonPlaces places;
  /** Null as long as they are being made, which takes a moment the first time. */
  private Bitmap[] pictures;
  private boolean picturesAreForWindows;

  private int chosen = NONE;
  private Held held = Held.NOTHING;
  private boolean isOnHeld; // the finger hasn't slid off it
  private float lastX;
  private float lastY;
  /** Of the button that is pinched: its size for two fingers that are 1 apart. */
  private float sizeForPinch;

  ButtonPage(MenuView menu) {
    super(menu);
    ring.setStyle(Paint.Style.STROKE);
  }

  /** For the touch controls that are chosen now. */
  void open() {
    places = options.buttonPlaces();
    chosen = NONE;
    held = Held.NOTHING;
    if (pictures != null && picturesAreForWindows == places.isWindows) {
      return;
    }
    pictures = null;
    picturesAreForWindows = places.isWindows;
    int count = places.mostCount();
    new Thread(() -> {
      Bitmap[] loaded = loadPictures(count);
      menu.post(() -> {
        pictures = loaded;
        menu.invalidate();
      });
    }).start();
  }

  /** One that can't be made is left out: its ring is drawn all the same. */
  private Bitmap[] loadPictures(int count) {
    Bitmap[] loaded = new Bitmap[count];
    try {
      File folder = menu.files.touchButtons(picturesAreForWindows);
      for (int i = 0; folder != null && i < count; i++) {
        loaded[i] = Pictures.load(folder, ButtonPlaces.picture(i));
      }
    } catch (IOException e) {
      Log.w("sasrt", "the buttons' pictures: " + e);
    }
    return loaded;
  }

  // ---- places

  private float height() {
    return MenuLayout.HEIGHT + 2 * layout.above;
  }

  private float x(int button) {
    return places.x(button, layout.width, height());
  }

  private float y(int button) {
    return places.y(button, layout.width, height()) - layout.above;
  }

  private float radius(int button) {
    return places.radius(button, layout.width, height());
  }

  // ---- drawing

  @Override
  void draw(Canvas canvas) {
    painter.drawClearBackground(canvas);
    if (pictures == null) {
      return; // (a moment)
    }
    drawTop(canvas);
    for (int i = places.first(); i < places.count(); i++) {
      if (pictures[i] != null) {
        painter.drawPicture(
            canvas, pictures[i], x(i), y(i), places.pictureSize(i, layout.width, height()), 255);
      }
      if (i == chosen || pictures[i] == null) {
        drawRing(canvas, i);
      }
    }
  }

  private void drawRing(Canvas canvas, int button) {
    float radius = radius(button) + 5;
    ring.setColor(0x5046d7ff);
    ring.setStrokeWidth(13);
    canvas.drawCircle(x(button), y(button), radius, ring);
    ring.setColor(0xffb8f4ff);
    ring.setStrokeWidth(3);
    canvas.drawCircle(x(button), y(button), radius, ring);
  }

  private void drawTop(Canvas canvas) {
    for (Held setting : settings()) {
      drawSetting(canvas, setting);
    }
    drawButton(canvas, Held.RESET, say("RESET ALL"));
    drawButton(canvas, Held.DONE, say("DONE"));
    String text = chosen == NONE ? say("Drag a button to move it. Pinch it with two fingers to change its size.")
                                 : places.name(chosen) + "  " + Math.round(places.size[chosen] * 100) + "%";
    float top = top() + TALL + 10;
    float middle = layout.width / 2;
    painter.parts.value(canvas, middle - TEXT_WIDE / 2, top, middle + TEXT_WIDE / 2, top + TEXT_TALL);
    painter.drawFitted(canvas, painter.din, text, middle, top + 27, 18, TEXT_WIDE - 40, Letters.ROUND_X, Color.WHITE);
  }

  /** What there is to choose for this layout. Only the Windows version has a button to look back; tilting has no wheel. */
  private Held[] settings() {
    if (places.isTilt) {
      return new Held[0];
    }
    return places.isWindows ? new Held[] {Held.WHEEL, Held.LOOK_BACK} : new Held[] {Held.WHEEL};
  }

  /** Its name, and in a bar whether it is on. */
  private void drawSetting(Canvas canvas, Held setting) {
    place(setting);
    painter.drawButton(canvas, box, false, held == setting && isOnHeld);
    float middle = box.centerY() + 6.5f;
    float state = box.right - 10 - STATE_WIDE;
    painter.parts.value(canvas, state, box.top + 9, state + STATE_WIDE, box.bottom - 9);
    painter.drawFitted(canvas, painter.bold, say(setting == Held.WHEEL ? "FIXED JOYSTICK" : "LOOK BACK BUTTON"),
        (box.left + state) / 2, middle, 17, state - box.left - 28, Letters.ROUND_X, Color.WHITE);
    boolean isOn = setting == Held.WHEEL ? places.wheelStays : places.looksBack;
    painter.drawFitted(canvas, painter.din, say(isOn ? "On" : "Off"), state + STATE_WIDE / 2, middle, 18,
        STATE_WIDE - 16, Letters.ROUND_X, Color.WHITE);
  }

  private float top() {
    return places.isWindows ? TOP_WINDOWS : TOP;
  }

  private void place(Held button) {
    float settings = settings().length * (SETTING_WIDE + GAP);
    float left = (layout.width - settings - 2 * WIDE - GAP) / 2;
    if (button == Held.WHEEL || button == Held.LOOK_BACK) {
      left += button == Held.LOOK_BACK ? SETTING_WIDE + GAP : 0;
      box.set(left, top(), left + SETTING_WIDE, top() + TALL);
      return;
    }
    left += settings + (button == Held.DONE ? WIDE + GAP : 0);
    box.set(left, top(), left + WIDE, top() + TALL);
  }

  private void drawButton(Canvas canvas, Held button, String label) {
    place(button);
    painter.drawButton(canvas, box, button == Held.DONE, held == button && isOnHeld);
    painter.drawFitted(canvas, painter.bold, label, box.centerX(), box.centerY() + 6.5f, 17, box.width() - 28,
        Letters.ROUND_X, Color.WHITE);
  }

  // ---- a finger

  void onTouch(MotionEvent event) {
    if (pictures == null) {
      return;
    }
    float x = layout.x(event);
    float y = layout.y(event);
    switch (event.getActionMasked()) {
      case MotionEvent.ACTION_DOWN:
        held = at(x, y);
        isOnHeld = true;
        break;
      case MotionEvent.ACTION_POINTER_DOWN:
        startPinch(event);
        break;
      case MotionEvent.ACTION_MOVE:
        if (held == Held.BUTTON) {
          move(x - lastX, y - lastY);
        } else if (held == Held.PINCH) {
          pinch(event);
        } else if (held != Held.NOTHING) {
          isOnHeld = isOn(held, x, y);
        }
        break;
      case MotionEvent.ACTION_POINTER_UP:
        if (held == Held.PINCH) {
          held = Held.NOTHING; // the finger that is left doesn't drag it along
          moveInside();
          places.save();
        }
        break;
      case MotionEvent.ACTION_UP:
        letGo();
        break;
      case MotionEvent.ACTION_CANCEL:
        held = Held.NOTHING;
        places.save();
        break;
      default:
        break;
    }
    lastX = x;
    lastY = y;
  }

  /** Two fingers are for the button that one of them is on, else for the one that lies nearest between them. */
  private void startPinch(MotionEvent event) {
    if (event.getPointerCount() != 2 || held != Held.BUTTON && held != Held.NOTHING) {
      return;
    }
    if (held == Held.NOTHING) {
      int touched = nearest(layout.x(event, 1), layout.y(event, 1), 1);
      chosen = touched != NONE ? touched
                               : nearest((layout.x(event, 0) + layout.x(event, 1)) / 2,
                                     (layout.y(event, 0) + layout.y(event, 1)) / 2, Float.MAX_VALUE);
    }
    held = Held.PINCH;
    sizeForPinch = places.size[chosen] / apart(event);
  }

  private void pinch(MotionEvent event) {
    if (event.getPointerCount() >= 2) {
      float size = Math.max(LEAST_SIZE, Math.min(MOST_SIZE, sizeForPinch * apart(event)));
      places.size[chosen] = Math.round(size * 100) / 100f;
    }
  }

  private float apart(MotionEvent event) {
    return Math.max(LEAST_PINCH, (float) Math.hypot(
        layout.x(event, 0) - layout.x(event, 1), layout.y(event, 0) - layout.y(event, 1)));
  }

  /** The buttons of the game lie over those at the top, so one of them comes first. */
  private Held at(float x, float y) {
    int touched = nearest(x, y, 1);
    if (touched != NONE) {
      chosen = touched;
      return Held.BUTTON;
    }
    for (Held setting : settings()) {
      if (isOn(setting, x, y)) {
        return setting;
      }
    }
    if (isOn(Held.RESET, x, y)) {
      return Held.RESET;
    }
    if (isOn(Held.DONE, x, y)) {
      return Held.DONE;
    }
    chosen = NONE;
    return Held.NOTHING;
  }

  private boolean isOn(Held button, float x, float y) {
    place(button);
    return box.contains(x, y);
  }

  /** Of those within reach, in times their own radius. */
  private int nearest(float x, float y, float reach) {
    int nearest = NONE;
    double least = Double.MAX_VALUE;
    for (int i = places.first(); i < places.count(); i++) {
      double distance = Math.hypot(x - x(i), y - y(i));
      if (distance < Math.max(radius(i), LEAST_TOUCH) * reach && distance < least) {
        least = distance;
        nearest = i;
      }
    }
    return nearest;
  }

  /** Not past the edge of the screen; one that reaches over it by itself can only go inwards. */
  private void move(float byX, float byY) {
    float radius = radius(chosen);
    places.move(chosen, within(byX, radius - x(chosen), layout.width - radius - x(chosen)),
        within(byY, radius - layout.above - y(chosen), height() - layout.above - radius - y(chosen)), layout.width,
        height());
  }

  /** All of a button that has become too large for where it is. */
  private void moveInside() {
    float radius = radius(chosen);
    float x = Math.max(radius, Math.min(layout.width - radius, x(chosen)));
    float y = Math.max(radius - layout.above, Math.min(height() - layout.above - radius, y(chosen)));
    places.move(chosen, x - x(chosen), y - y(chosen), layout.width, height());
  }

  private static float within(float value, float least, float most) {
    return Math.max(Math.min(least, 0), Math.min(Math.max(most, 0), value));
  }

  private void letGo() {
    Held button = held;
    held = Held.NOTHING;
    if (button == Held.NOTHING || !isOnHeld) {
      return;
    }
    if (button == Held.LOOK_BACK) {
      places.looksBack = !places.looksBack;
      chosen = NONE;
    } else if (button == Held.WHEEL) {
      places.wheelStays = !places.wheelStays;
    } else if (button == Held.RESET) {
      places.restore();
      chosen = NONE;
    }
    places.save();
    if (button == Held.DONE) {
      menu.goBack();
    } else if (button != Held.BUTTON && button != Held.PINCH) {
      Sound.make(Sound.SELECT);
    }
  }
}
