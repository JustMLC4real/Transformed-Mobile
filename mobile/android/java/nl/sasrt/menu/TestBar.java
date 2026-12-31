package nl.sasrt.menu;

import static nl.sasrt.common.Words.say;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import java.io.IOException;
import nl.sasrt.files.Art;
import nl.sasrt.settings.Options;

/**
 * Over the race of the device test: that it is a test, which level is drawn, and how far it is. A view of its own, only
 * as large as what it shows, so the game itself has nothing to do for it.
 */
public final class TestBar extends View {
  /** What the game says of its test. */
  public interface Source {
    /** -1: the race has not begun. */
    int level();

    /** From 0 to 1. */
    float progress();
  }

  private static final int EVERY = 100; // ms
  /** Of what is left to go, what the bar moves on each time: it glides there. */
  private static final float GLIDE = .3f;

  // Sizes in the menus' units.
  private static final float WIDE = 560;
  private static final float TALL = 160;
  private static final float FROM_TOP = 8;
  private static final float SIDE = 26;
  private static final float BAR_AT = 104;
  private static final float BAR_SCALE = 1.1f;
  private static final float KNOB = 32; // half of it

  /** Under the window, which lets the race through: so that the texts can be read on snow as well. */
  private static final int BEHIND = 0xc0062a5c;

  private final Source source;
  private final Runnable move = this::move;
  final MenuPainter painter;
  private final Paint plain = new Paint(Paint.ANTI_ALIAS_FLAG);
  private final boolean isTurned; // see Lying
  private final float unit;
  private float shown;

  public TestBar(Context context, Source source, int pictureHeight, boolean isTurned) throws IOException {
    super(context);
    this.source = source;
    this.isTurned = isTurned;
    unit = pictureHeight / MenuLayout.HEIGHT;
    painter = new MenuPainter(new MenuLayout(), new Art(context), false);
  }

  /** In the middle of the picture's top edge. */
  public FrameLayout.LayoutParams place() {
    int wide = Math.round(WIDE * unit);
    int tall = Math.round((TALL + FROM_TOP) * unit);
    return isTurned ? new FrameLayout.LayoutParams(tall, wide, Gravity.RIGHT | Gravity.CENTER_VERTICAL)
                    : new FrameLayout.LayoutParams(wide, tall, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
  }

  @Override
  protected void onWindowVisibilityChanged(int visibility) {
    super.onWindowVisibilityChanged(visibility);
    removeCallbacks(move);
    if (visibility == VISIBLE) {
      move();
    }
  }

  /** Never back, also when there turns out to be less to do. */
  private void move() {
    float now = source.progress();
    shown = now >= 1 ? 1 : Math.max(shown, shown + (now - shown) * GLIDE);
    invalidate();
    postDelayed(move, EVERY);
  }

  @Override
  protected void onDraw(Canvas canvas) {
    if (isTurned) {
      canvas.translate(getWidth(), 0);
      canvas.rotate(90);
    }
    canvas.scale(unit, unit);
    canvas.translate(0, FROM_TOP);
    plain.setColor(BEHIND);
    canvas.drawRoundRect(4, 4, WIDE - 4, TALL - 4, 24, 24, plain);
    painter.drawPanel(canvas, 0, 0, WIDE, TALL, say("DEVICE TEST"));
    int level = source.level();
    String what = level < 0 ? say("Loading the race") : say("Now testing: %s", Options.levelName(level));
    painter.drawFitted(canvas, painter.din, what, WIDE / 2, 70, 18, WIDE - 2 * SIDE, Letters.ROUND_X, Color.WHITE);
    drawBar(canvas);
    painter.drawFitted(canvas, painter.din, say("The game drives by itself."), WIDE / 2, 147, 14,
        WIDE - 2 * SIDE, Letters.ROUND_X, MenuPainter.SOFT);
  }

  /** The game's own slider, as while the files are copied. */
  private void drawBar(Canvas canvas) {
    float knob = SIDE + KNOB + (WIDE - 2 * (SIDE + KNOB)) * shown;
    if (painter.parts != null) {
      painter.parts.slider(canvas, SIDE, WIDE - SIDE, BAR_AT, BAR_SCALE, (knob - SIDE) / (WIDE - 2 * SIDE));
      painter.parts.knob(canvas, knob, BAR_AT, BAR_SCALE);
    }
    painter.drawBold(canvas, Math.round(shown * 100) + "%", knob, BAR_AT + 6, 16, Letters.ROUND_X);
  }
}
