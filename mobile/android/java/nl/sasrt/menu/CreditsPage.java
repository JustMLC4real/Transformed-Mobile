package nl.sasrt.menu;

import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Shader;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import nl.sasrt.common.Bytes;

/**
 * The credits: as those of the game (its movie of them), whose names stand in assets/credits.txt, with the makers of
 * this version before them. They roll by themselves, until the player moves them.
 */
final class CreditsPage extends MenuPage {
  /** How far below its place the first line comes in. */
  static final float START = -560;
  /** How far apart the movie's lines are, and how far they go in a second. */
  private static final float LINE_HEIGHT = 31.46f;
  private static final float SPEED = 120;
  /** How long the names wait after the player moved them (nanoseconds), and how long they take to be at speed again. */
  private static final long REST = 3_000_000_000L;
  private static final float SPEED_UP_TIME = .6f;

  private static final float FIRST_LINE = 110;
  private static final float LETTER_HEIGHT = 18.5f;
  private static final int HEADING_COLOUR = 0xff91f1fc;

  /** A heading has a > before it, as in the iOS version's own list; before a second column is a tab. */
  private String[] lines;
  private long waitsUntil;
  private long lastPicture;
  /** The part of the speed that it is at. */
  private float pace;

  CreditsPage(MenuView menu) {
    super(menu);
  }

  /** Has them roll at once. */
  void restart() {
    waitsUntil = 0;
    pace = 1;
  }

  private String[] readLines() {
    String port = ">" + say("Android version") + "\nJustMLC\n\n>Re-Transformed\nTyaap\n\n\n";
    try (InputStream in = menu.getContext().getAssets().open("credits.txt")) {
      return (port + new String(Bytes.readAll(in), StandardCharsets.UTF_8)).split("\n");
    } catch (IOException e) {
      throw new RuntimeException(e);
    }
  }

  @Override
  void draw(Canvas canvas) {
    if (lines == null) {
      lines = readLines();
    }
    roll();
    MenuScroll scroll = menu.scroll;
    painter.fill.setShader(
        new LinearGradient(0, 0, layout.width * .62f, 0, 0xd9000010, 0x00000010, Shader.TileMode.CLAMP));
    canvas.drawRect(-60, -layout.above, layout.width, MenuLayout.HEIGHT + layout.above, painter.fill);
    painter.fill.setShader(null);
    float logoHeight = Math.min(300, (layout.right - layout.left) * .27f);
    float logoWidth = logoHeight * painter.pictures.logo.getWidth() / painter.pictures.logo.getHeight();
    painter.drawPicture(canvas, painter.pictures.logo, layout.right - 40 - logoWidth / 2, 340, logoHeight, 255);
    int first = Math.max(0, (int) ((scroll.position - FIRST_LINE - layout.above) / LINE_HEIGHT));
    for (int i = first; i < lines.length; i++) {
      float y = FIRST_LINE + i * LINE_HEIGHT - scroll.position;
      if (y > 745 + layout.above) {
        break;
      }
      drawLine(canvas, lines[i], y);
    }
    // (as large and as high as on the game's own pages)
    painter.parts.scrollBar(canvas, layout.right - 12, 149, 1, scroll.position / scroll.end);
  }

  private void roll() {
    MenuScroll scroll = menu.scroll;
    scroll.end = FIRST_LINE + (lines.length - 1) * LINE_HEIGHT - 360; // (the last line ends in the middle)
    long now = System.nanoTime();
    float seconds = Math.min(.1f, (now - lastPicture) / 1e9f);
    lastPicture = now;
    if (scroll.isMoved()) {
      waitsUntil = now + REST;
      pace = 0;
    } else if (now >= waitsUntil && !menu.isAsking()) {
      pace = Math.min(1, pace + seconds / SPEED_UP_TIME);
      scroll.position = Math.min(scroll.end, scroll.position + SPEED * pace * seconds);
    }
    boolean isRolling = scroll.position < scroll.end;
    menu.keepAwake(isRolling);
    if (isRolling) {
      menu.postInvalidateOnAnimation();
    }
  }

  private void drawLine(Canvas canvas, String line, float y) {
    float x = layout.left + 104;
    if (line.isEmpty()) {
      return;
    }
    if (line.charAt(0) == '>') {
      painter.drawText(canvas, line.substring(1), x, y, LETTER_HEIGHT, Letters.FROM_X, HEADING_COLOUR);
      return;
    }
    int tab = line.indexOf('\t');
    String name = tab < 0 ? line : line.substring(0, tab);
    painter.drawText(canvas, name, x, y, LETTER_HEIGHT, Letters.FROM_X, Color.WHITE);
    if (tab >= 0) {
      painter.drawText(canvas, line.substring(tab + 1), x + 323, y, LETTER_HEIGHT, Letters.FROM_X, Color.WHITE);
    }
  }
}
