package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import java.io.File;
import java.io.IOException;

/** The iOS version's round buttons, for the device test (Art.testButtons). */
public final class RoundButtons {
  static final int EXIT = 0;
  static final int RESUME = 1;
  static final int QUIT = 2;
  private static final String[] NAMES = {"exit", "resume", "quit"};

  private final MenuPainter painter;
  /** Null without the iOS version: then the start screen's ball stands in for them. */
  private final Bitmap[] blue;
  private final Bitmap[] red;

  public RoundButtons(TestBar bar, File folder) throws IOException {
    painter = bar.painter;
    if (folder == null) {
      blue = null;
      red = null;
      return;
    }
    blue = new Bitmap[NAMES.length];
    red = new Bitmap[NAMES.length];
    for (int i = 0; i < NAMES.length; i++) {
      blue[i] = Pictures.load(folder, NAMES[i]);
      red[i] = Pictures.load(folder, NAMES[i] + "_red");
    }
  }

  /** Round x and y; a pressed one is red. */
  void draw(Canvas canvas, int button, boolean isPressed, float x, float y, float size) {
    if (blue != null) {
      painter.drawPicture(canvas, (isPressed ? red : blue)[button], x, y, size, 255);
    } else {
      painter.parts.ball(canvas, x, y, size / 2, isPressed);
      if (button == EXIT) {
        painter.drawBold(canvas, "X", x, y + size * .13f, size * .36f, Letters.ROUND_X);
      }
    }
  }
}
