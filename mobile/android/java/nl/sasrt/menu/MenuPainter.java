package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import java.io.File;
import java.io.IOException;
import nl.sasrt.files.Art;

/**
 * Draws what the start screen's pages are made of: texts, pictures, buttons, panels. In the look of the game's own
 * menus once that is made of the player's files (Art), and before that in a plain one that is like it.
 */
final class MenuPainter {
  static final int CYAN = 0xff19d3ff;
  static final int SOFT = 0xffb9dcf5;
  static final int GOLD = 0xffffc42e;
  static final int GREEN = 0xff8dffb0;

  /** From this height on what is chosen gets a line round it: the edge of the game's buttons is as wide as they are high. */
  private static final float NO_BUTTON = 100;

  private final MenuLayout layout;
  /** Without the game's own pictures and letters, as these are not there yet: the next two are null then. */
  final boolean isPlain;
  final Pictures pictures;
  final Parts parts;
  final Letters bold;
  final Letters din;

  final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
  private final Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
  private final Path path = new Path();
  private final RectF box = new RectF();

  /** hasPictures: false for what is drawn over the game, which needs the memory itself. */
  MenuPainter(MenuLayout layout, Art art, boolean hasPictures) throws IOException {
    this.layout = layout;
    isPlain = !art.hasMenu();
    line.setStyle(Paint.Style.STROKE);
    if (isPlain) {
      pictures = null;
      parts = null;
      bold = new Letters(true);
      din = new Letters(false);
    } else {
      File folder = art.menu();
      pictures = hasPictures ? new Pictures(folder) : null;
      parts = new Parts(folder);
      bold = new Letters(folder, "bold");
      din = new Letters(folder, "din");
    }
  }

  // ---- texts

  /** The colour of the texts that wrap() draws. */
  void setTextColour(int colour) {
    boolean isWhite = (colour & 0xffffff) == 0xffffff;
    text.setAlpha(Color.alpha(colour));
    text.setColorFilter(isWhite ? null : new PorterDuffColorFilter(colour | 0xff000000, PorterDuff.Mode.MULTIPLY));
  }

  /** Bold and white. */
  void drawBold(Canvas canvas, String what, float x, float y, float high, int align) {
    text.setColorFilter(null);
    text.setAlpha(255);
    bold.draw(canvas, what, x, y, high, align, text);
  }

  void drawText(Canvas canvas, String what, float x, float y, float high, int align, int colour) {
    setTextColour(colour);
    din.draw(canvas, what, x, y, high, align, text);
  }

  /** A text made smaller where it would not fit. */
  void drawFitted(
      Canvas canvas, Letters letters, String what, float x, float y, float high, float room, int align, int colour) {
    float width = letters.width(what, high);
    setTextColour(colour);
    letters.draw(canvas, what, x, y, width > room ? high * room / width : high, align, text);
  }

  /** A text over more lines, in the colour that was set; see Letters.wrap. */
  float wrap(Canvas canvas, String what, float x, float y, float room, float high, float lineHeight, int align) {
    return din.wrap(canvas, what, x, y, room, high, lineHeight, align, text);
  }

  /** What a page is called, and a line under it. */
  void drawHeading(Canvas canvas, String title, String about) {
    drawHeading(canvas, title, about, layout.right);
  }

  /** The same, for texts that may be long: they end before that place. */
  void drawHeading(Canvas canvas, String title, String about, float end) {
    float left = layout.left + 6;
    drawFitted(canvas, bold, title, left, 72, 34, end - left, Letters.FROM_X, Color.WHITE);
    drawFitted(canvas, din, about, left + 2, 100, 15.5f, end - left, Letters.FROM_X, SOFT);
  }

  // ---- pictures and shapes

  void drawBackground(Canvas canvas) {
    if (isPlain) {
      drawGradient(
          canvas, 0, -layout.above, layout.width, MenuLayout.HEIGHT + layout.above, 0xff0b2f8a, 0xff1560c8, 0xff061440);
      return;
    }
    drawClearBackground(canvas);
    drawGradient(
        canvas, 0, -layout.above, layout.width, MenuLayout.HEIGHT + layout.above, 0xcc061c5e, 0x66103f9a, 0xe6051038);
  }

  /** The picture without the blue over it; only when the game's pictures are there. */
  void drawClearBackground(Canvas canvas) {
    // the picture is 16 wide and 9 high, and covers the screen
    float scale = Math.max(layout.width / 16, (MenuLayout.HEIGHT + 2 * layout.above) / 9);
    box.set(layout.width / 2 - 8 * scale, 360 - 4.5f * scale, layout.width / 2 + 8 * scale, 360 + 4.5f * scale);
    fill.setAlpha(255);
    fill.setShader(null);
    canvas.drawBitmap(pictures.background, null, box, fill);
  }

  /** From the first colour above to the last below. */
  private void drawGradient(Canvas canvas, float left, float top, float right, float bottom, int... colours) {
    fill.setShader(new LinearGradient(0, top, 0, bottom, colours, null, Shader.TileMode.CLAMP));
    canvas.drawRect(left, top, right, bottom, fill);
    fill.setShader(null);
  }

  /** A picture round x and y. */
  void drawPicture(Canvas canvas, Bitmap picture, float x, float y, float high, int alpha) {
    float halfWidth = high * picture.getWidth() / picture.getHeight() / 2;
    fill.setShader(null);
    fill.setAlpha(alpha);
    box.set(x - halfWidth, y - high / 2, x + halfWidth, y + high / 2);
    canvas.drawBitmap(picture, null, box, fill);
    fill.setAlpha(255);
  }

  /** A picture that fills a place, with what does not fit left off; null: it is not here yet. */
  void drawFilling(Canvas canvas, Bitmap picture, RectF place) {
    fill.setShader(null);
    fill.setColor(0xff0a1c52);
    canvas.drawRect(place, fill);
    fill.setColor(Color.BLACK);
    if (picture == null) {
      return;
    }
    place(picture, place, Math.max(place.width() / picture.getWidth(), place.height() / picture.getHeight()));
    canvas.save();
    canvas.clipRect(place);
    canvas.drawBitmap(picture, null, box, fill);
    canvas.restore();
  }

  /** A small dark plate for a text over a picture. */
  void drawPlate(Canvas canvas, String what, float x, float y, float high, int colour) {
    float half = din.width(what, high) / 2 + 12;
    fill.setColor(0xc8061238);
    canvas.drawRoundRect(x - half, y - high - 7, x + half, y + 8, 9, 9, fill);
    fill.setColor(Color.BLACK);
    drawText(canvas, what, x, y, high, Letters.ROUND_X, colour);
  }

  /** All of a picture, as large as fits in a place. */
  void drawWhole(Canvas canvas, Bitmap picture, RectF place) {
    place(picture, place, Math.min(place.width() / picture.getWidth(), place.height() / picture.getHeight()));
    canvas.drawBitmap(picture, null, box, fill);
  }

  /** Where a picture of that scale is when it is in the middle of a place: in box. */
  private void place(Bitmap picture, RectF place, float scale) {
    float halfWidth = picture.getWidth() * scale / 2;
    float halfHeight = picture.getHeight() * scale / 2;
    box.set(place.centerX() - halfWidth, place.centerY() - halfHeight, place.centerX() + halfWidth,
        place.centerY() + halfHeight);
  }

  void drawLine(Canvas canvas, float left, float right, float y, int colour) {
    line.setColor(colour);
    line.setStrokeWidth(1.4f);
    canvas.drawLine(left, y, right, y, line);
  }

  /** The green mark of what is there. */
  void drawTick(Canvas canvas, float x, float y, float radius) {
    fill.setShader(new RadialGradient(
        x - radius * .3f, y - radius * .4f, radius * 1.4f, 0xff8dffa0, 0xff0f9a3c, Shader.TileMode.CLAMP));
    canvas.drawCircle(x, y, radius, fill);
    fill.setShader(null);
    line.setColor(Color.WHITE);
    line.setStrokeWidth(radius * .14f);
    canvas.drawCircle(x, y, radius, line);
    line.setStrokeWidth(radius * .28f);
    path.reset();
    path.moveTo(x - radius * .46f, y + radius * .04f);
    path.lineTo(x - radius * .12f, y + radius * .4f);
    path.lineTo(x + radius * .5f, y - radius * .36f);
    canvas.drawPath(path, line);
  }

  // ---- buttons

  /** The glowing edge of what is chosen. */
  void drawEdge(Canvas canvas, RectF area) {
    if (parts != null && area.height() < NO_BUTTON) {
      parts.buttonEdge(canvas, area);
      return;
    }
    path.reset();
    path.addRoundRect(area.left - 3, area.top - 3, area.right + 3, area.bottom + 3, 10, 10, Path.Direction.CW);
    line.setShader(null);
    for (int i = 4; i > 0; i--) { // from wide and faint to narrow
      line.setColor(CYAN);
      line.setAlpha(26 + (4 - i) * 14);
      line.setStrokeWidth(3 + i * 3.4f);
      canvas.drawPath(path, line);
    }
    line.setColor(CYAN);
    line.setStrokeWidth(3);
    canvas.drawPath(path, line);
  }

  /** A button as the menus have them: steel, or deep blue and lit in the middle when it is the one to press. */
  void drawButton(Canvas canvas, RectF area, boolean isLit, boolean isDown) {
    if (parts != null) {
      parts.button(canvas, area, isLit || isDown);
      return;
    }
    path.reset();
    path.addRoundRect(area, 7, 7, Path.Direction.CW);
    if (isLit) {
      fill.setShader(new RadialGradient(area.centerX(), area.centerY(), area.width() * .55f,
          isDown ? 0xff5c7cf0 : 0xff3a55c8, 0xff070d38, Shader.TileMode.CLAMP));
    } else {
      int[] steel = {isDown ? 0xe66f86c4 : 0xd9566a9e, isDown ? 0xe64a62a6 : 0xd92b3d74, 0xe6141f4c};
      fill.setShader(
          new LinearGradient(0, area.top, 0, area.bottom, steel, new float[] {0, .3f, 1}, Shader.TileMode.CLAMP));
    }
    canvas.drawPath(path, fill);
    fill.setShader(new LinearGradient(
        0, area.top, 0, area.top + area.height() * .45f, 0x66ffffff, 0x0affffff, Shader.TileMode.CLAMP));
    box.set(area.left + 3, area.top + 2.5f, area.right - 3, area.top + area.height() * .42f);
    canvas.drawRoundRect(box, 5, 5, fill);
    fill.setShader(null);
    line.setColor(isLit ? 0xff7fb4ff : 0x80a9c3ee);
    line.setStrokeWidth(1.6f);
    canvas.drawPath(path, line);
  }

  /** The bar that a setting's value is in. */
  void drawValue(Canvas canvas, float left, float top, float right, float bottom) {
    if (parts != null) {
      parts.value(canvas, left, top, right, bottom);
      return;
    }
    box.set(left, top, right, bottom);
    fill.setColor(0xff123a9c);
    canvas.drawRoundRect(box, 4, 4, fill);
  }

  // ---- panels

  /** The same without a title; only when the game's pictures are there. */
  void drawWindow(Canvas canvas, RectF area) {
    parts.window(canvas, area.left, area.top, area.right, area.bottom, false);
  }

  /** The menus' see-through blue panel with its fine stripes and its title bar. */
  void drawPanel(Canvas canvas, float left, float top, float right, float bottom, String title) {
    if (parts != null) {
      parts.window(canvas, left, top, right, bottom, true);
    } else {
      drawPlainPanel(canvas, left, top, right, bottom);
    }
    drawFitted(canvas, bold, title, (left + right) / 2, top + 34, 19, right - left - 40, Letters.ROUND_X, Color.WHITE);
  }

  private void drawPlainPanel(Canvas canvas, float left, float top, float right, float bottom) {
    path.reset();
    path.addRoundRect(left, top, right, bottom, 12, 12, Path.Direction.CW);
    fill.setShader(new LinearGradient(0, top, 0, bottom, 0xd90b4f8c, 0xd90a74b8, Shader.TileMode.CLAMP));
    canvas.drawPath(path, fill);
    fill.setShader(null);
    canvas.save();
    canvas.clipPath(path);
    line.setColor(0x12ffffff);
    line.setStrokeWidth(1.6f);
    for (float x = left - (bottom - top); x < right; x += 7) {
      canvas.drawLine(x, bottom, x + (bottom - top), top, line);
    }
    drawGradient(canvas, left, top, right, top + 50, 0xe60a2a5c, 0xe6124a86);
    line.setColor(0x9948c4f2);
    line.setStrokeWidth(1.6f);
    canvas.drawLine(left, top + 50, right, top + 50, line);
    canvas.restore();
    line.setColor(0xff0a3e74);
    line.setStrokeWidth(7);
    canvas.drawPath(path, line);
    line.setColor(0xff37b7ea);
    line.setStrokeWidth(2.4f);
    canvas.drawPath(path, line);
  }

  /** The panel of a question, which lets less of the page through. */
  void drawQuestionPanel(Canvas canvas, float left, float top, float right, float bottom, String title) {
    if (parts != null) {
      parts.window(canvas, left, top, right, bottom, true);
      drawFitted(canvas, bold, title, layout.width / 2, top + 35, 20, right - left - 60, Letters.ROUND_X, Color.WHITE);
      return;
    }
    path.reset();
    path.addRoundRect(left, top, right, bottom, 12, 12, Path.Direction.CW);
    fill.setColor(0xe6062a5c);
    canvas.drawPath(path, fill);
    fill.setColor(Color.BLACK);
    drawPanel(canvas, left, top, right, bottom, title);
  }
}
