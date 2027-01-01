package nl.sasrt.game;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import java.io.IOException;
import java.util.function.Supplier;
import nl.sasrt.common.Words;
import nl.sasrt.files.Art;
import nl.sasrt.menu.Letters;

/**
 * Tells the player at the bottom of the picture the code with which a friend comes into the lobby, when the player asks for
 * it there; or that the friend's lobby was not found. A view of its own over the picture, as Readout.
 */
final class OnlineNote extends View {
  /** What the host tells instead of a code (OnlineNote in host/online/calls.cpp). */
  private static final String NOT_FOUND = "?";

  private static final int EVERY = 300; // ms
  private static final float HIGH = .034f; // of its capitals, as a part of the picture's height

  private final Supplier<String> note;
  private final Runnable look = this::look;
  private final Letters letters;
  private final Paint white = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
  private final Paint dark = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
  private final Paint ground = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final boolean isTurned; // see Lying
  private final float high;
  private final int wide;
  private final int tall;

  private String text = "";

  OnlineNote(Context context, Supplier<String> note, int pictureWidth, int pictureHeight, boolean isTurned)
      throws IOException {
    super(context);
    this.note = note;
    this.isTurned = isTurned;
    Art art = new Art(context);
    letters = art.hasMenu() ? new Letters(art.menu(), "bold") : new Letters(true);
    dark.setColorFilter(new PorterDuffColorFilter(Color.BLACK, PorterDuff.Mode.SRC_IN));
    ground.setColor(0xB0001030);
    high = pictureHeight * HIGH;
    wide = pictureWidth;
    tall = (int) Math.ceil(high * 2.4f);
  }

  /** At the bottom of the picture, just over what the game's menus have there. */
  FrameLayout.LayoutParams place() {
    int above = Math.round(tall * 1.5f);
    FrameLayout.LayoutParams place = isTurned
        ? new FrameLayout.LayoutParams(tall, wide, Gravity.LEFT | Gravity.CENTER_VERTICAL)
        : new FrameLayout.LayoutParams(wide, tall, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
    place.setMargins(isTurned ? above : 0, 0, 0, isTurned ? 0 : above);
    return place;
  }

  @Override
  protected void onWindowVisibilityChanged(int visibility) {
    super.onWindowVisibilityChanged(visibility);
    removeCallbacks(look);
    if (visibility == VISIBLE) {
      look();
    }
  }

  private void look() {
    String now = note.get();
    String wanted = now.isEmpty() ? ""
        : now.equals(NOT_FOUND)   ? Words.say("There is no game with that code")
                                  : Words.say("The code for your friend: %s", now);
    if (!wanted.equals(text)) {
      text = wanted;
      invalidate();
    }
    postDelayed(look, EVERY);
  }

  @Override
  protected void onDraw(Canvas canvas) {
    if (text.isEmpty()) {
      return;
    }
    if (isTurned) {
      canvas.translate(tall, 0);
      canvas.rotate(90);
    }
    float half = letters.width(text, high) / 2 + high * 1.5f;
    canvas.drawRoundRect(wide / 2f - half, tall * .05f, wide / 2f + half, tall * .9f, high, high, ground);
    letters.draw(canvas, text, wide / 2f + high / 9, high * 1.65f + high / 9, high, Letters.ROUND_X, dark);
    letters.draw(canvas, text, wide / 2f, high * 1.65f, high, Letters.ROUND_X, white);
  }
}
