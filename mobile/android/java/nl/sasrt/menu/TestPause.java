package nl.sasrt.menu;

import static nl.sasrt.common.Words.say;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

/** Over the race of the device test while it is paused, as the game's own pause menu: go on, or quit. */
public final class TestPause extends View {
  private static final int BEHIND = 0xa0040c2c;
  private static final float SIZE = 270;
  private static final float FROM_MIDDLE = 170;
  /** Where the word stands under the sign, and how wide it may be, as parts of the size. */
  private static final float WORD_DOWN = .2f;
  private static final float WORD_ROOM = .68f;
  private static final float WORD_HEIGHT = 24;
  /** The one that a pad or a key would press is larger. */
  private static final float LARGER = 1.1f;
  private static final int FADE = 140; // ms

  private static final int NONE = 0; // (not one of RoundButtons that is here)

  private final MenuPainter painter;
  private final MenuLayout layout = new MenuLayout();
  private final RoundButtons buttons;
  private final Runnable resume;
  private final Runnable quit;
  private int pressed = NONE;
  private int chosen = NONE;

  public TestPause(Context context, TestBar bar, RoundButtons buttons, Runnable resume, Runnable quit) {
    super(context);
    painter = bar.painter;
    this.buttons = buttons;
    this.resume = resume;
    this.quit = quit;
  }

  public void show(boolean isShown, boolean withKeys) {
    pressed = NONE;
    chosen = withKeys ? RoundButtons.RESUME : NONE;
    animate().cancel();
    setVisibility(isShown ? VISIBLE : GONE);
    if (isShown) {
      setAlpha(0);
      animate().alpha(1).setDuration(FADE);
    }
  }

  @Override
  protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
    layout.resize(width, height);
  }

  private boolean isTurned() {
    return getHeight() > getWidth();
  }

  @Override
  protected void onDraw(Canvas canvas) {
    canvas.drawColor(BEHIND);
    if (isTurned()) {
      canvas.translate(getWidth(), 0);
      canvas.rotate(90);
    }
    canvas.scale(layout.unit, layout.unit);
    canvas.translate(0, layout.above);
    drawButton(canvas, RoundButtons.RESUME, say("RESUME"));
    drawButton(canvas, RoundButtons.QUIT, say("QUIT"));
  }

  private float middleOf(int button) {
    return layout.width / 2 + (button == RoundButtons.RESUME ? -FROM_MIDDLE : FROM_MIDDLE);
  }

  private void drawButton(Canvas canvas, int button, String word) {
    float x = middleOf(button);
    float size = button == chosen ? SIZE * LARGER : SIZE;
    buttons.draw(canvas, button, button == pressed, x, MenuLayout.HEIGHT / 2, size);
    painter.drawFitted(canvas, painter.bold, word, x, MenuLayout.HEIGHT / 2 + size * WORD_DOWN + WORD_HEIGHT / 2,
        WORD_HEIGHT, size * WORD_ROOM, Letters.ROUND_X, Color.WHITE);
  }

  private int buttonAt(MotionEvent event) {
    float x = (isTurned() ? event.getY() : event.getX()) / layout.unit;
    float y = (isTurned() ? getWidth() - event.getX() : event.getY()) / layout.unit - layout.above;
    for (int button : new int[] {RoundButtons.RESUME, RoundButtons.QUIT}) {
      if (Math.hypot(x - middleOf(button), y - MenuLayout.HEIGHT / 2) < SIZE / 2) {
        return button;
      }
    }
    return NONE;
  }

  @Override
  public boolean onTouchEvent(MotionEvent event) {
    int button = buttonAt(event);
    int action = event.getActionMasked();
    if (action == MotionEvent.ACTION_DOWN) {
      chosen = NONE;
      pressed = button;
    } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL || button != pressed) {
      if (action == MotionEvent.ACTION_UP && button == pressed) {
        press(button);
      }
      pressed = NONE;
    }
    invalidate();
    return true;
  }

  private void press(int button) {
    if (button == RoundButtons.RESUME) {
      resume.run();
    } else if (button == RoundButtons.QUIT) {
      quit.run();
    }
  }

  /** A key or a pad's button went down. Going back is going on with the test. */
  public void onKey(int code) {
    switch (code) {
      case KeyEvent.KEYCODE_DPAD_LEFT:
        chosen = RoundButtons.RESUME;
        invalidate();
        break;
      case KeyEvent.KEYCODE_DPAD_RIGHT:
        chosen = RoundButtons.QUIT;
        invalidate();
        break;
      case KeyEvent.KEYCODE_BUTTON_A:
      case KeyEvent.KEYCODE_DPAD_CENTER:
      case KeyEvent.KEYCODE_ENTER:
      case KeyEvent.KEYCODE_SPACE:
        press(chosen == NONE ? RoundButtons.RESUME : chosen);
        break;
      case KeyEvent.KEYCODE_BACK:
      case KeyEvent.KEYCODE_ESCAPE:
      case KeyEvent.KEYCODE_BUTTON_B:
      case KeyEvent.KEYCODE_BUTTON_START:
        resume.run();
        break;
      default:
    }
  }
}
