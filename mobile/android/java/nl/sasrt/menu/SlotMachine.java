package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.RectF;
import android.graphics.Shader;
import java.io.File;
import java.io.IOException;
import java.util.Random;
import nl.sasrt.common.Words;
import nl.sasrt.sound.Sound;

/**
 * The slot machine of the game's loading screen, to pass the time while the player's files are copied.
 * Its pictures, sounds, reels and places are the game's own; here it is free, and nothing is won with it.
 */
public final class SlotMachine {
  /** How large it is, in the units of its pictures. */
  static final float WIDE = 770;
  static final float HIGH = 588;
  /** Where that begins, counted from the corner of the frame's picture. */
  private static final float LEFT = 31;
  private static final float TOP = -18;

  /** The pictures on the game's three reels, from top to bottom. */
  private static final int[][] REELS = {{8, 7, 6, 2, 7, 3, 6, 5, 4, 3, 2, 1, 8, 4, 3, 8, 7, 6, 5, 4},
      {1, 2, 3, 4, 5, 6, 2, 7, 8, 6, 4, 3, 1, 2, 3, 4, 8, 7, 6, 5},
      {5, 6, 7, 8, 8, 2, 6, 2, 3, 4, 5, 7, 8, 4, 2, 1, 1, 2, 3, 4}};
  private static final int REEL_COUNT = REELS.length;
  private static final int REEL_LENGTH = 20;
  private static final int LAST_REEL = REEL_COUNT - 1;
  private static final int KINDS = 8;

  // Places on the frame's picture.
  private static final float REEL_LEFT = 61;
  private static final float REEL_STEP = 200;
  private static final float REEL_TOP = 97;
  private static final float REEL_BOTTOM = 453;
  private static final float REEL_MIDDLE = 280;
  private static final float PICTURE_STEP = 120;

  // Seconds. A spin's time counts from when the coin is in.
  private static final float COIN_FALLS = .3f;
  private static final float BOUNCE_STEP = .1f;
  private static final float SETTLES = .4f;
  /** How long it stays busy after that, for the player to see what it brought. */
  private static final float SHOWS = 1.4f;
  private static final float RESULT_STAYS = 2.6f;

  /** How a reel comes to rest: the game's five steps of 6 frames, in pictures past its stop. */
  private static final float[] BOUNCE = {.067f, -.067f, .042f, -.017f, 0};

  // How far the sounds of a spin are; from REELS_TURN on, that is the number of the reel whose stop comes next.
  private static final int COIN_IN = 0;
  private static final int REELS_TURN = 1;
  private static final int REELS_STOPPED = REELS_TURN + REEL_COUNT;
  private static final int OVER = REELS_STOPPED + 1;

  private final Bitmap frame;
  private final Bitmap title;
  private final Bitmap bar;
  private final Bitmap slit;
  private final Bitmap coin;
  /** By their number in REELS, from 1 on. */
  private final Bitmap[] fruit = new Bitmap[KINDS + 1];
  private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
  /** Darker above and below: the reels are round. */
  private final Shader reelShade =
      new LinearGradient(0, 100, 0, 450, new int[] {0xe0000000, 0x66000000, 0, 0, 0x66000000, 0xe0000000},
          new float[] {0, .13f, .29f, .71f, .87f, 1}, Shader.TileMode.CLAMP);
  private final RectF box = new RectF();
  private final Letters letters;
  private final Random random = new Random();

  /** When each reel stops, and how many pictures go by before that. */
  private final float[] stopTime = new float[REEL_COUNT];
  private final float[] distance = new float[REEL_COUNT];
  /** The picture each reel stops at. */
  private final int[] stopAt = {17, 9, 6};
  private long began; // 0: there was no spin yet
  private int stage = OVER;
  private boolean isWon;
  private boolean isClosed;

  SlotMachine(File folder, Letters letters) throws IOException {
    this.letters = letters;
    frame = Pictures.load(folder, "slot");
    title = Pictures.load(folder, "slot_title");
    bar = Pictures.load(folder, "slot_bar");
    slit = Pictures.load(folder, "slot_slit");
    coin = Pictures.load(folder, "coin");
    for (int kind = 1; kind <= KINDS; kind++) {
      fruit[kind] = Pictures.load(folder, "fruit" + kind);
    }
  }

  /** Seconds since the coin was in; less than 0 while it still falls. */
  private float spinTime() {
    return (System.nanoTime() - began) / 1e9f - COIN_FALLS;
  }

  /** Throws a coin in, unless the reels still turn. */
  void spin() {
    if (stage < OVER || isClosed) {
      return;
    }
    began = System.nanoTime();
    stage = COIN_IN;
    int[] shown = chooseStops();
    isWon = shown[0] == shown[1] && shown[1] == shown[2];
    stopTime[0] = 1.1f;
    stopTime[1] = 1.7f;
    stopTime[2] = shown[0] == shown[1] ? 3.4f : 2.4f; // (the last one takes longer when it matters)
    for (int reel = 0; reel < REEL_COUNT; reel++) {
      int picturesPerSecond = reel == LAST_REEL ? 9 : 12;
      while (distance[reel] < stopTime[reel] * picturesPerSecond) {
        distance[reel] += REEL_LENGTH;
      }
    }
    Sound.make(Sound.COIN);
  }

  /** Chooses where each reel stops: one in four times three the same, else by chance. Gives the pictures there. */
  private int[] chooseStops() {
    int same = random.nextInt(4) == 0 ? 1 + random.nextInt(KINDS) : 0;
    int[] shown = new int[REEL_COUNT];
    for (int reel = 0; reel < REEL_COUNT; reel++) {
      int stop;
      do {
        stop = random.nextInt(REEL_LENGTH);
      } while (same != 0 && REELS[reel][stop] != same);
      distance[reel] = Math.floorMod(stopAt[reel] - stop, REEL_LENGTH);
      stopAt[reel] = stop;
      shown[reel] = REELS[reel][stop];
    }
    return shown;
  }

  /** Takes no more coins; whether it is still busy with the last one, or has only just shown what it brought. */
  public boolean closeAndIsBusy() {
    isClosed = true;
    return began != 0 && spinTime() < stopTime[LAST_REEL] + SETTLES + SHOWS;
  }

  /** Stops the sound of the reels when the machine goes away. */
  public void leave() {
    if (stage >= REELS_TURN && stage < REELS_STOPPED) {
      Sound.make(Sound.REELS_OFF);
    }
    stage = OVER;
    isClosed = false;
  }

  private void makeSounds(float time) {
    if (stage == COIN_IN && time >= 0) {
      Sound.make(Sound.REELS);
      stage = REELS_TURN;
    }
    while (stage >= REELS_TURN && stage < REELS_STOPPED && time >= stopTime[stage - REELS_TURN]) {
      int reel = stage - REELS_TURN;
      if (reel == LAST_REEL) {
        Sound.make(Sound.REELS_OFF);
      }
      Sound.make(Sound.REEL_STOPS[reel]);
      stage++;
    }
    if (stage == REELS_STOPPED && time >= stopTime[LAST_REEL] + SETTLES) {
      Sound.make(isWon ? Sound.WIN : Sound.LOSE);
      stage = OVER;
    }
  }

  /** How many pictures a reel still has to go. */
  private float distanceLeft(int reel, float time) {
    if (time <= 0) {
      return distance[reel];
    }
    if (time < stopTime[reel]) {
      float part = 1 - time / stopTime[reel];
      return reel == LAST_REEL ? distance[reel] * (float) Math.pow(part, 1.7) : distance[reel] * part;
    }
    float steps = (time - stopTime[reel]) / BOUNCE_STEP;
    int step = (int) steps;
    if (step >= BOUNCE.length) {
      return 0;
    }
    float before = step == 0 ? 0 : BOUNCE[step - 1];
    return -(before + (BOUNCE[step] - before) * (steps - step));
  }

  /** Draws it with its corner at 0,0 in its own units. */
  void draw(Canvas canvas) {
    float time = began == 0 ? 1e6f : spinTime();
    makeSounds(time);
    boolean isShown = stage == OVER && began != 0; // what the last spin brought
    boolean isLit = isShown && isWon;
    canvas.save();
    canvas.translate(-LEFT, -TOP);
    for (int reel = 0; reel < REEL_COUNT; reel++) {
      drawReel(canvas, reel, time, isLit);
    }
    canvas.drawBitmap(frame, 0, 0, paint);
    canvas.drawBitmap(title, 64, -32, paint);
    drawBar(canvas, isLit);
    drawText(canvas, Words.say("BONUS CHANCE"), 353, 33, 44, 500);
    drawText(canvas, message(time, isShown), 351, 513, 30, 480);
    canvas.drawBitmap(slit, 658, 153, paint);
    if (stage == OVER || time < 0) {
      drawCoin(canvas, time);
    }
    canvas.restore();
  }

  private void drawReel(Canvas canvas, int reel, float time, boolean isLit) {
    float left = REEL_LEFT + reel * REEL_STEP;
    float position = stopAt[reel] + distanceLeft(reel, time);
    int middle = (int) Math.floor(position);
    canvas.save();
    canvas.clipRect(left - 3, REEL_TOP, left + 183, REEL_BOTTOM);
    paint.setColor(Color.WHITE);
    canvas.drawRect(left - 3, REEL_TOP, left + 183, REEL_BOTTOM, paint);
    for (int row = -2; row <= 2; row++) {
      float y = REEL_MIDDLE + (middle + row - position) * PICTURE_STEP;
      boolean isWinning = isLit && row == 0;
      float half = 70 * (isWinning ? 1.06f + .06f * (float) Math.sin(time * 9) : 1);
      box.set(left + 90 - half, y - half, left + 90 + half, y + half);
      Bitmap picture = fruit[REELS[reel][Math.floorMod(middle + row, REEL_LENGTH)]];
      canvas.drawBitmap(picture, null, box, paint);
    }
    paint.setShader(reelShade);
    canvas.drawRect(left - 3, REEL_TOP, left + 183, REEL_BOTTOM, paint);
    paint.setShader(null);
    paint.setColor(Color.BLACK);
    canvas.restore();
  }

  /** The bar below, with what the machine says. */
  private void drawBar(Canvas canvas, boolean isLit) {
    int[] colours = isLit ? new int[] {0xffffc93c, 0xffb86a00} : new int[] {0xff1c93cc, 0xff1378b4, 0xff0b3f86};
    paint.setShader(new LinearGradient(0, 476, 0, 550, colours, null, Shader.TileMode.CLAMP));
    canvas.drawRect(82, 474, 609, 550, paint);
    paint.setShader(new LinearGradient(0, 476, 0, 500, 0x66ffffff, 0x1affffff, Shader.TileMode.CLAMP));
    canvas.drawRect(82, 474, 609, 500, paint);
    paint.setShader(null);
    canvas.drawBitmap(bar, 64, 458, paint);
  }

  private String message(float time, boolean isShown) {
    if (isShown && time < stopTime[LAST_REEL] + SETTLES + RESULT_STAYS) {
      return Words.say(isWon ? "WINNER!" : "NO WINNER THIS TIME!");
    }
    return isShown || began == 0 ? Words.say("SPIN FOR FREE") : "";
  }

  /** The coin waits beside the slot, or goes into it. */
  private void drawCoin(Canvas canvas, float time) {
    boolean isWaiting = stage == OVER;
    float in = isWaiting ? 0 : Math.max(0, 1 + time / COIN_FALLS);
    float x = 691 - in * 92;
    float swell = isWaiting ? 1 + .04f * (float) Math.sin(System.nanoTime() / 1e9 * 5 % (2 * Math.PI)) : 1;
    float half = 54.5f * swell;
    canvas.save();
    if (!isWaiting) {
      canvas.clipRect(709, 0, 900, 550);
    }
    box.set(x + 54.5f - half, 261 - half, x + 54.5f + half, 261 + half);
    canvas.drawBitmap(coin, null, box, paint);
    canvas.restore();
  }

  /** A text with its shadow, round x and y; made smaller where it would not fit. */
  private void drawText(Canvas canvas, String text, float x, float y, float high, float room) {
    float width = letters.width(text, high);
    if (width > room) {
      high *= room / width;
    }
    paint.setColorFilter(new PorterDuffColorFilter(0xff06123a, PorterDuff.Mode.MULTIPLY));
    letters.draw(canvas, text, x + 2, y + high / 2 + 3, high, Letters.ROUND_X, paint);
    paint.setColorFilter(null);
    letters.draw(canvas, text, x, y + high / 2, high, Letters.ROUND_X, paint);
  }
}
