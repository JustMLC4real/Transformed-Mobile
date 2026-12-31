package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.util.SparseArray;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;

/**
 * The game's own letters (Art): a picture with all of them, and a text that says where each is. Until the player's
 * files are there, the phone's letters.
 *
 * <p>A text's size is told by the height of its capitals.
 */
public final class Letters {
  static final int FROM_X = 0;
  public static final int ROUND_X = 1;
  static final int UP_TO_X = 2;

  private static final int PHONE_TEXT_SIZE = 100;
  /** How high the phone's capitals are at that size. */
  private static final int PHONE_CAPITAL = 71;

  /** Where a letter is in the picture, and how it stands on its line. */
  private static final class Glyph {
    int x;
    int y;
    int width;
    int height;
    int left;
    int up;
    int step;
  }

  private final Bitmap page;
  private final SparseArray<Glyph> glyphs = new SparseArray<>();
  /** How much two letters next to each other move, by pairKey. */
  private final HashMap<Integer, Integer> pairs = new HashMap<>();
  private final float capital; // how high a capital is in the picture
  private final Rect from = new Rect();
  private final RectF to = new RectF();
  private final Paint phoneLetters; // null: the game's own

  /** The phone's own letters. */
  public Letters(boolean isBold) {
    page = null;
    capital = PHONE_CAPITAL;
    phoneLetters = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
    phoneLetters.setTypeface(isBold ? Typeface.create("sans-serif-condensed", Typeface.BOLD)
                                    : Typeface.create("sans-serif", Typeface.NORMAL));
    phoneLetters.setTextSize(PHONE_TEXT_SIZE);
    phoneLetters.setColor(0xffffffff);
  }

  /** The game's: name.png and name.txt, which SaveLetters in host/art/start_screen.cpp makes. */
  public Letters(File folder, String name) throws IOException {
    phoneLetters = null;
    page = Pictures.load(folder, name);
    File list = new File(folder, name + ".txt");
    try (BufferedReader reader = new BufferedReader(new InputStreamReader(new FileInputStream(list)))) {
      String line;
      while ((line = reader.readLine()) != null) {
        readLine(line.split(" "));
      }
    }
    capital = glyphs.get('H').height;
  }

  /** "g" and a letter's numbers, or "k" with two letters and what they move. */
  private void readLine(String[] parts) {
    if (parts[0].equals("g")) {
      Glyph glyph = new Glyph();
      glyph.x = Integer.parseInt(parts[2]);
      glyph.y = Integer.parseInt(parts[3]);
      glyph.width = Integer.parseInt(parts[4]);
      glyph.height = Integer.parseInt(parts[5]);
      glyph.left = Integer.parseInt(parts[6]);
      glyph.up = Integer.parseInt(parts[7]);
      glyph.step = Integer.parseInt(parts[8]);
      glyphs.put(Integer.parseInt(parts[1]), glyph);
    } else if (parts[0].equals("k")) {
      pairs.put(pairKey(Integer.parseInt(parts[1]), Integer.parseInt(parts[2])), Integer.parseInt(parts[3]));
    }
  }

  private static int pairKey(int first, int second) {
    return second << 16 | first;
  }

  /** A text of somebody else with only letters that are there: others as the nearest one, or left out. */
  String known(String text) {
    if (phoneLetters != null) {
      return text;
    }
    StringBuilder known = new StringBuilder();
    for (char letter : text.replace("\u2026", "...").replace("\r", "").toCharArray()) {
      if (letter == '\u2018' || letter == '\u2019') {
        letter = '\'';
      } else if (letter == '\u201c' || letter == '\u201d') {
        letter = '"';
      } else if (letter == '\u2013' || letter == '\u2014' || letter == '\u2022') {
        letter = '-';
      }
      if (letter == '\n' || glyphs.get(letter) != null) {
        known.append(letter);
      } else {
        char plain = Normalizer.normalize(String.valueOf(letter), Normalizer.Form.NFKD).charAt(0);
        known.append(glyphs.get(plain) != null ? String.valueOf(plain) : "");
      }
    }
    return known.toString().trim();
  }

  private Glyph glyphOf(char letter) {
    Glyph glyph = glyphs.get(letter);
    return glyph != null ? glyph : glyphs.get('?');
  }

  /** How much the letter at this place in a text moves for the one before it. */
  private int pairStep(String text, int index) {
    if (index == 0) {
      return 0;
    }
    Integer step = pairs.get(pairKey(text.charAt(index - 1), text.charAt(index)));
    return step == null ? 0 : step;
  }

  /** How wide a text is with capitals that high. */
  public float width(String text, float high) {
    if (phoneLetters != null) {
      return phoneLetters.measureText(text) * high / capital;
    }
    float width = 0;
    for (int i = 0; i < text.length(); i++) {
      width += glyphOf(text.charAt(i)).step + pairStep(text, i);
    }
    return width * high / capital;
  }

  /** Draws a text whose capitals stand on y; align: FROM_X, ROUND_X or UP_TO_X. */
  public void draw(Canvas canvas, String text, float x, float y, float high, int align, Paint paint) {
    float scale = high / capital;
    if (align != FROM_X) {
      x -= width(text, high) * align / 2;
    }
    if (phoneLetters != null) {
      drawPhoneLetters(canvas, text, x, y, scale, paint);
      return;
    }
    for (int i = 0; i < text.length(); i++) {
      Glyph glyph = glyphOf(text.charAt(i));
      if (i > 0) {
        x += pairStep(text, i) * scale;
      }
      if (glyph.width > 0 && glyph.height > 0) {
        from.set(glyph.x, glyph.y, glyph.x + glyph.width, glyph.y + glyph.height);
        to.set(x + glyph.left * scale, y - glyph.up * scale, x + (glyph.left + glyph.width) * scale,
            y + (glyph.height - glyph.up) * scale);
        canvas.drawBitmap(page, from, to, paint);
      }
      x += glyph.step * scale;
    }
  }

  private void drawPhoneLetters(Canvas canvas, String text, float x, float y, float scale, Paint paint) {
    phoneLetters.setAlpha(paint.getAlpha());
    phoneLetters.setColorFilter(paint.getColorFilter());
    canvas.save();
    canvas.translate(x, y);
    canvas.scale(scale, scale);
    canvas.drawText(text, 0, 0, phoneLetters);
    canvas.restore();
  }

  /** The first lines of a text that is so wide; when there is more, the last one ends in dots. */
  List<String> firstLines(String text, float high, float width, int most) {
    List<String> lines = new ArrayList<>();
    String line = "";
    for (String word : text.split(" ")) {
      String longer = line.isEmpty() ? word : line + " " + word;
      if (line.isEmpty() || width(longer, high) <= width) {
        line = longer;
        continue;
      }
      if (lines.size() == most - 1) {
        while (width(line + "...", high) > width && line.contains(" ")) {
          line = line.substring(0, line.lastIndexOf(' '));
        }
        line += "...";
        break;
      }
      lines.add(line);
      line = word;
    }
    lines.add(line);
    return lines;
  }

  /**
   * Draws a text over as many lines as it needs, and says where the next line would stand. Without a canvas it only
   * says that, to know how high it gets.
   */
  float wrap(
      Canvas canvas, String text, float x, float y, float width, float high, float lineHeight, int align, Paint paint) {
    for (String paragraph : text.split("\n", -1)) {
      StringBuilder line = new StringBuilder();
      for (String word : paragraph.split(" ")) {
        if (line.length() > 0 && width(line + " " + word, high) > width) {
          if (canvas != null) {
            draw(canvas, line.toString(), x, y, high, align, paint);
          }
          y += lineHeight;
          line.setLength(0);
        }
        if (line.length() > 0) {
          line.append(' ');
        }
        line.append(word);
      }
      if (canvas != null) {
        draw(canvas, line.toString(), x, y, high, align, paint);
      }
      y += lineHeight;
    }
    return y;
  }
}
