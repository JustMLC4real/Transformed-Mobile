package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.Rect;
import android.graphics.RectF;
import java.io.File;
import java.io.IOException;
import java.util.HashMap;

/**
 * The windows, buttons, tabs and sliders of the game's own menus, put together out of their parts (Art) as the game
 * does it: a filling, the gloss over it, and the glowing edge of what is chosen. Sizes in the pictures are in their own
 * pixels; "scale" is how many of the menu's units one of those becomes.
 */
final class Parts {
  private static final String[] NAMES = {"tab", "tab_lit", "tab_gloss", "tab_frame", "ball", "ball_lit", "left",
      "right", "mark", "mark_in", "back_ball", "ball_shine", "back_arrow", "line", "line_lit", "knob", "value",
      "value_gloss", "scroll", "scroll_pill", "bar", "bar_lit", "bar_gloss", "bar_frame", "box", "box_lit", "box_gloss",
      "box_frame", "edge_square", "edge_round", "edge_side", "edge_low", "fill_round", "stripes"};

  // The window's look, as measured in the game.
  private static final int WINDOW_COLOUR = 0xff00a8ff;
  private static final int WINDOW_ALPHA = 153;
  private static final int STRIPES_ALPHA = 92;
  private static final int WINDOW_EDGE_COLOUR = 0x8500001e;
  /** The size of the pictures of its corners and edges, and how large they are drawn. */
  private static final int CORNER = 36;
  /** How wide the dark band along the edge is, and how far down the place for the title goes. */
  private static final float BAND = 8;
  private static final float TITLE_BOTTOM = 46;

  /** From this height on a button is made of the higher kind of picture. */
  private static final float HIGH_BUTTON = 56;
  /** What the pictures of buttons have around them for the glowing edge. */
  private static final float BUTTON_BORDER = 13;

  /** Where the ball of a tab is, and how large it is. */
  static final class Ball {
    float x;
    float y;
    float scale;
  }

  private final HashMap<String, Bitmap> pictures = new HashMap<>();
  /** Without soft edges: the pieces of one part have to join. */
  private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
  private final Rect from = new Rect();
  private final RectF to = new RectF();

  Parts(File folder) throws IOException {
    for (String name : NAMES) {
      pictures.put(name, Pictures.load(folder, name));
    }
  }

  // ---- pieces of pictures

  private void piece(Canvas canvas, Bitmap picture, int fromLeft, int fromTop, int fromRight, int fromBottom,
      float left, float top, float right, float bottom) {
    if (right <= left || bottom <= top) {
      return;
    }
    from.set(fromLeft, fromTop, fromRight, fromBottom);
    to.set(left, top, right, bottom);
    canvas.drawBitmap(picture, from, to, paint);
  }

  private void whole(Canvas canvas, Bitmap picture, float left, float top, float right, float bottom) {
    piece(canvas, picture, 0, 0, picture.getWidth(), picture.getHeight(), left, top, right, bottom);
  }

  /**
   * A part made as wide as is needed: its ends keep their shape, and what is between them is stretched. The ends are
   * as wide as told in the picture's pixels.
   */
  private void stretched(
      Canvas canvas, String name, float left, float top, float right, float scale, int leftEnd, int rightEnd) {
    Bitmap picture = pictures.get(name);
    int width = picture.getWidth();
    int height = picture.getHeight();
    float bottom = top + height * scale;
    float middleLeft = left + leftEnd * scale;
    float middleRight = right - rightEnd * scale;
    if (middleLeft > middleRight) {
      middleLeft = left + (right - left) * leftEnd / (leftEnd + rightEnd);
      middleRight = middleLeft;
    }
    piece(canvas, picture, 0, 0, leftEnd, height, left, top, middleLeft, bottom);
    piece(canvas, picture, leftEnd, 0, width - rightEnd, height, middleLeft, top, middleRight, bottom);
    piece(canvas, picture, width - rightEnd, 0, width, height, middleRight, top, right, bottom);
  }

  private void centred(Canvas canvas, String name, float x, float y, float high, int alpha) {
    Bitmap picture = pictures.get(name);
    float halfWidth = high * picture.getWidth() / picture.getHeight() / 2;
    paint.setAlpha(alpha);
    whole(canvas, picture, x - halfWidth, y - high / 2, x + halfWidth, y + high / 2);
    paint.setAlpha(255);
  }

  private void tint(int colour) {
    paint.setAlpha(Color.alpha(colour));
    paint.setColorFilter(new PorterDuffColorFilter(colour | 0xff000000, PorterDuff.Mode.MULTIPLY));
  }

  private void stopTinting() {
    paint.setAlpha(255);
    paint.setColorFilter(null);
  }

  // ---- buttons: a narrow kind ("bar"), and one for higher ones ("box")

  private void buttonPart(Canvas canvas, RectF button, String part) {
    boolean isLow = button.height() < HIGH_BUTTON;
    String kind = isLow ? "bar" : "box";
    float scale = button.height() / (isLow ? 32 : 70);
    int end = isLow ? 40 : 44;
    float border = BUTTON_BORDER * scale;
    stretched(canvas, kind + part, button.left - border, button.top - border, button.right + border, scale, end, end);
  }

  void button(Canvas canvas, RectF button, boolean isLit) {
    buttonPart(canvas, button, isLit ? "_lit" : "");
    buttonPart(canvas, button, "_gloss");
  }

  /** The glowing edge of a button. Its picture is dark inside, which belongs behind the button: that is left out. */
  void buttonEdge(Canvas canvas, RectF button) {
    canvas.save();
    canvas.clipOutRect(button.left + 1.5f, button.top + 1.5f, button.right - 1.5f, button.bottom - 1.5f);
    buttonPart(canvas, button, "_frame");
    canvas.restore();
  }

  /** The thinner edge, in a colour of choice. */
  void thinEdge(Canvas canvas, RectF area, int colour) {
    float scale = area.height() / 80;
    float border = 8 * scale;
    stretched(canvas, "mark_in", area.left - border, area.top - border, area.right + border, scale, 40, 40);
    tint(colour);
    stretched(canvas, "mark", area.left - border, area.top - border, area.right + border, scale, 40, 40);
    stopTinting();
  }

  // ---- windows

  /**
   * The window of the game's warnings: see-through blue with fine stripes, square above and round below, a dark band
   * along its edge, and a dark place for the title.
   */
  void window(Canvas canvas, float left, float top, float right, float bottom, boolean hasTitle) {
    windowFilling(canvas, left, top, right, bottom);
    tint(WINDOW_EDGE_COLOUR);
    windowEdge(canvas, left, top, right, bottom);
    stopTinting();
    float stripesTop = top + BAND;
    if (hasTitle) {
      float titleBottom = top + TITLE_BOTTOM;
      paint.setColor(WINDOW_EDGE_COLOUR);
      canvas.drawRect(left + BAND, top + BAND, right - BAND, titleBottom, paint);
      paint.setColor(Color.BLACK);
      stripesTop = titleBottom + 2;
    }
    stripes(canvas, left + BAND, stripesTop, right - BAND, bottom - BAND);
  }

  private void windowFilling(Canvas canvas, float left, float top, float right, float bottom) {
    paint.setColor(WINDOW_COLOUR);
    paint.setAlpha(WINDOW_ALPHA);
    canvas.drawRect(left, top, right, bottom - CORNER, paint);
    canvas.drawRect(left + CORNER, bottom - CORNER, right - CORNER, bottom, paint);
    paint.setColor(Color.BLACK);
    tint(WINDOW_ALPHA << 24 | WINDOW_COLOUR & 0xffffff);
    corners(canvas, pictures.get("fill_round"), left, bottom - CORNER, right);
  }

  private void windowEdge(Canvas canvas, float left, float top, float right, float bottom) {
    Bitmap side = pictures.get("edge_side");
    Bitmap low = pictures.get("edge_low");
    corners(canvas, pictures.get("edge_square"), left, top, right);
    corners(canvas, pictures.get("edge_round"), left, bottom - CORNER, right);
    // (without the pictures' outermost pixels, which would show at the joins)
    piece(canvas, side, 0, 4, CORNER, 32, left, top + CORNER, left + CORNER, bottom - CORNER);
    piece(canvas, low, 4, 0, 32, CORNER, left + CORNER, bottom - CORNER, right - CORNER, bottom);
    canvas.save();
    canvas.scale(-1, 1, right - CORNER / 2f, 0);
    piece(canvas, side, 0, 4, CORNER, 32, right - CORNER, top + CORNER, right, bottom - CORNER);
    canvas.restore();
    canvas.save();
    canvas.scale(1, -1, 0, top + CORNER / 2f);
    piece(canvas, low, 4, 0, 32, CORNER, left + CORNER, top, right - CORNER, top + CORNER);
    canvas.restore();
  }

  /** A corner on the left, and the same one mirrored on the right. */
  private void corners(Canvas canvas, Bitmap picture, float left, float top, float right) {
    piece(canvas, picture, 0, 0, CORNER, CORNER, left, top, left + CORNER, top + CORNER);
    float mirroredLeft = right - CORNER;
    canvas.save();
    canvas.scale(-1, 1, mirroredLeft + CORNER / 2f, 0);
    piece(canvas, picture, 0, 0, CORNER, CORNER, mirroredLeft, top, mirroredLeft + CORNER, top + CORNER);
    canvas.restore();
  }

  private void stripes(Canvas canvas, float left, float top, float right, float bottom) {
    Bitmap picture = pictures.get("stripes");
    canvas.save();
    canvas.clipRect(left, top, right, bottom);
    paint.setAlpha(STRIPES_ALPHA);
    for (float x = left; x < right; x += picture.getWidth()) {
      whole(canvas, picture, x, top, x + picture.getWidth(), bottom);
    }
    canvas.restore();
    paint.setAlpha(255);
  }

  // ---- tabs and the round places of pictures

  /** A tab of the main menu; tells where its ball is. */
  void tab(Canvas canvas, float left, float top, float right, float high, boolean isLit, Ball ball) {
    float scale = high / 54;
    float pictureLeft = left - 17 * scale;
    float pictureRight = right + 17 * scale;
    float pictureTop = top - 31 * scale;
    stretched(canvas, isLit ? "tab_lit" : "tab", pictureLeft, pictureTop, pictureRight, scale, 75, 125);
    stretched(canvas, "tab_gloss", pictureLeft, pictureTop, pictureRight, scale, 75, 125);
    if (isLit) {
      stretched(canvas, "tab_frame", pictureLeft, pictureTop, pictureRight, scale, 75, 125);
    }
    ball.x = pictureRight - 73 * scale;
    ball.y = pictureTop + 45 * scale;
    ball.scale = scale;
  }

  void ball(Canvas canvas, float x, float y, float radius, boolean isLit) {
    centred(canvas, isLit ? "ball_lit" : "ball", x, y, radius * 2 / .927f, 255);
  }

  void ballShine(Canvas canvas, float x, float y, float radius) {
    centred(canvas, "ball_shine", x, y, radius * 2 / .91f, 255);
  }

  void backButton(Canvas canvas, float x, float y, float radius, boolean isLit) {
    if (isLit) {
      ball(canvas, x, y, radius, true);
    } else {
      centred(canvas, "back_ball", x, y, radius * 2 / .91f, 255);
    }
    ballShine(canvas, x, y, radius);
    centred(canvas, "back_arrow", x, y, radius * 2.1f, 255);
  }

  // ---- settings and sliders

  /** The arrow beside a setting: to the left (way less than 0) or to the right; faint when it goes no further. */
  void arrow(Canvas canvas, float x, float y, int way, boolean isPossible) {
    centred(canvas, way < 0 ? "left" : "right", x, y, 46, isPossible ? 255 : 60);
  }

  /** The place for what a setting is at, as the game's switches have it. */
  void value(Canvas canvas, float left, float top, float right, float bottom) {
    float scale = (bottom - top) / 32;
    stretched(canvas, "value", left, top, right, scale, 8, 8);
    stretched(canvas, "value_gloss", left, top, right, scale, 8, 8);
  }

  /** A slider's line, of which a part (0 to 1) is lit. */
  void slider(Canvas canvas, float left, float right, float y, float scale, float litPart) {
    float top = y - 30 * scale;
    stretched(canvas, "line", left, top, right, scale, 6, 6);
    if (litPart <= 0) {
      return;
    }
    canvas.save();
    canvas.clipRect(left, top, left + (right - left) * litPart, top + 58 * scale);
    stretched(canvas, "line_lit", left, top, right, scale, 6, 6);
    canvas.restore();
  }

  void knob(Canvas canvas, float x, float y, float scale) {
    centred(canvas, "knob", x, y, 58 * scale, 255);
  }

  /**
   * The menus' scroll bar: a picture of 32 x 451 that the game never stretches, with a knob that goes 332 down
   * (position: 0 the top, 1 the end).
   */
  void scrollBar(Canvas canvas, float left, float top, float scale, float position) {
    Bitmap bar = pictures.get("scroll");
    Bitmap knob = pictures.get("scroll_pill");
    float knobLeft = left + 6 * scale;
    float knobTop = top + (40 + 332 * Math.max(0, Math.min(1, position))) * scale;
    whole(canvas, bar, left, top, left + bar.getWidth() * scale, top + bar.getHeight() * scale);
    whole(canvas, knob, knobLeft, knobTop, knobLeft + knob.getWidth() * scale, knobTop + knob.getHeight() * scale);
  }
}
