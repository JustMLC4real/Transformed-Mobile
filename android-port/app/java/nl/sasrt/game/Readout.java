package nl.sasrt.game;

import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.os.BatteryManager;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.Locale;
import java.util.function.IntSupplier;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import nl.sasrt.files.Art;
import nl.sasrt.menu.Letters;

/**
 * Numbers in the game's own letters at the top of the picture: how many frames a second the game draws, how much memory
 * it takes, and how warm the battery is (Android tells an app nothing of how warm the chip is). It is a view of its own
 * over the picture, only as large as the text, so the game itself has nothing to do for it.
 */
final class Readout extends View {
  private static final int EVERY = 1000; // ms
  /** For each of Options.readout: the widest text, with one number more each time. */
  private static final String[] WIDEST = {"", "888 FPS", "888 FPS   8.88 GB", "888 FPS   8.88 GB   888°C"};
  private static final int WITH_MEMORY = 2;
  private static final int WITH_WARMTH = 3;
  /** What the game's process takes now, of what is in it itself: "VmRSS:   1234567 kB". */
  private static final Path STATUS = Paths.get("/proc/self/status");
  private static final Pattern MEMORY = Pattern.compile("VmRSS:\\s+(\\d+) kB");
  private static final double KB_IN_GB = 1 << 20;
  /** How high its capitals are, as a part of the picture's height. */
  private static final float HIGH = .022f;

  private final IntSupplier frames;
  private final int numbers;
  private final Runnable count = this::count;
  private final Letters letters;
  private final Paint white = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
  private final Paint dark = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
  private final boolean isTurned; // see Lying
  private final float high;
  private final float edge;
  private final int wide;
  private final int tall;

  private String text = "";
  private int framesBefore;
  private long timeBefore; // 0: nothing to compare with

  /** frames: how many the game has drawn since its start; numbers: how many to show. */
  Readout(Context context, IntSupplier frames, int numbers, int pictureHeight, boolean isTurned) throws IOException {
    super(context);
    this.frames = frames;
    this.numbers = numbers;
    this.isTurned = isTurned;
    Art art = new Art(context);
    letters = art.hasMenu() ? new Letters(art.menu(), "bold") : new Letters(true);
    dark.setColorFilter(new PorterDuffColorFilter(Color.BLACK, PorterDuff.Mode.SRC_IN));
    high = pictureHeight * HIGH;
    edge = high / 9;
    wide = (int) Math.ceil(letters.width(WIDEST[numbers], high) + 4 * edge);
    tall = (int) Math.ceil(high * 1.6f);
  }

  /** In the middle of the picture's top edge. */
  FrameLayout.LayoutParams place() {
    return isTurned ? new FrameLayout.LayoutParams(tall, wide, Gravity.RIGHT | Gravity.CENTER_VERTICAL)
                    : new FrameLayout.LayoutParams(wide, tall, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
  }

  @Override
  protected void onWindowVisibilityChanged(int visibility) {
    super.onWindowVisibilityChanged(visibility);
    removeCallbacks(count);
    timeBefore = 0;
    if (visibility == VISIBLE) {
      count();
    }
  }

  private void count() {
    int now = frames.getAsInt();
    long time = System.nanoTime();
    if (timeBefore != 0) {
      text = Math.round((now - framesBefore) * 1e9 / (time - timeBefore)) + " FPS";
      if (numbers >= WITH_MEMORY) {
        text += memory();
      }
      if (numbers >= WITH_WARMTH) {
        text += warmth();
      }
      invalidate();
    }
    framesBefore = now;
    timeBefore = time;
    postDelayed(count, EVERY);
  }

  private static String memory() {
    try {
      Matcher found = MEMORY.matcher(new String(Files.readAllBytes(STATUS), StandardCharsets.US_ASCII));
      return found.find() ? String.format(Locale.ROOT, "   %.2f GB", Long.parseLong(found.group(1)) / KB_IN_GB) : "";
    } catch (IOException e) {
      return "";
    }
  }

  private String warmth() {
    Intent battery = getContext().registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
    int tenths = battery == null ? 0 : battery.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0);
    return tenths <= 0 ? "" : "   " + Math.round(tenths / 10f) + "°C";
  }

  @Override
  protected void onDraw(Canvas canvas) {
    if (isTurned) {
      canvas.translate(tall, 0);
      canvas.rotate(90);
    }
    for (int x = -1; x <= 1; x++) {
      for (int y = -1; y <= 1; y++) {
        draw(canvas, x * edge, y * edge, dark);
      }
    }
    draw(canvas, 0, 0, white);
  }

  private void draw(Canvas canvas, float x, float y, Paint paint) {
    letters.draw(canvas, text, wide / 2f + x, high * 1.3f + y, high, Letters.ROUND_X, paint);
  }
}
