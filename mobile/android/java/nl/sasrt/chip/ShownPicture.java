package nl.sasrt.chip;

import android.graphics.Bitmap;
import android.graphics.Color;

/** The picture that the chip test shows (host/chip/chip_test.cpp): 8 by 8 cells, each of a colour of its own. */
final class ShownPicture {
  private static final int CELLS_ACROSS = 8;
  private static final int POINTS_ACROSS = 24; // in each cell, so that thin strips are seen too
  private static final int EDGE = 3; // pixels, where two colours may run into each other
  private static final int SAME = 14; // of 255: the screen's colours may be rounded
  private static final float MOST_WRONG = .01f;

  private ShownPicture() {
  }

  static boolean isIn(Bitmap screen) {
    int width = screen.getWidth();
    int height = screen.getHeight();
    int wrong = 0;
    for (int cell = 0; cell < CELLS_ACROSS * CELLS_ACROSS; cell++) {
      int left = width * (cell % CELLS_ACROSS) / CELLS_ACROSS + EDGE;
      int right = width * (cell % CELLS_ACROSS + 1) / CELLS_ACROSS - EDGE;
      int top = height * (cell / CELLS_ACROSS) / CELLS_ACROSS + EDGE;
      int bottom = height * (cell / CELLS_ACROSS + 1) / CELLS_ACROSS - EDGE;
      for (int point = 0; point < POINTS_ACROSS * POINTS_ACROSS; point++) {
        int x = left + (right - left - 1) * (point % POINTS_ACROSS) / (POINTS_ACROSS - 1);
        int y = top + (bottom - top - 1) * (point / POINTS_ACROSS) / (POINTS_ACROSS - 1);
        if (!isNear(screen.getPixel(x, y), cell)) {
          wrong++;
        }
      }
    }
    return wrong <= MOST_WRONG * CELLS_ACROSS * CELLS_ACROSS * POINTS_ACROSS * POINTS_ACROSS;
  }

  /** As chip::ColourOf (painter.cpp): red, green and blue each one of four strengths, by the digits of the number. */
  private static boolean isNear(int pixel, int cell) {
    return Math.abs(Color.red(pixel) - strength(cell)) <= SAME
        && Math.abs(Color.green(pixel) - strength(cell >> 2)) <= SAME
        && Math.abs(Color.blue(pixel) - strength(cell >> 4)) <= SAME;
  }

  private static int strength(int digit) {
    return Math.round(((digit & 3) + 1) * 255 / 4f);
  }
}
