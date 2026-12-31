package nl.sasrt.menu;

import android.content.Context;
import android.graphics.Canvas;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;

/**
 * The way out of the device test, where the race has its pause button: opens TestPause. It is all that is there of the
 * race screen.
 */
public final class ExitButton extends View {
  // In units of a 720th of the picture's height, as the iOS version has it (TouchLayout.h).
  private static final float WIDE = 144;
  private static final float TALL = 138;
  private static final float FROM_RIGHT = 72;
  private static final float FROM_TOP = 66;
  private static final float SIZE = 106;

  private final RoundButtons buttons;
  private final boolean isTurned; // see Lying
  private final float unit;

  public ExitButton(Context context, RoundButtons buttons, int pictureHeight, boolean isTurned, Runnable press) {
    super(context);
    this.buttons = buttons;
    this.isTurned = isTurned;
    unit = pictureHeight / MenuLayout.HEIGHT;
    setOnClickListener(view -> press.run());
  }

  public FrameLayout.LayoutParams place() {
    int wide = Math.round(WIDE * unit);
    int tall = Math.round(TALL * unit);
    return isTurned ? new FrameLayout.LayoutParams(tall, wide, Gravity.RIGHT | Gravity.BOTTOM)
                    : new FrameLayout.LayoutParams(wide, tall, Gravity.TOP | Gravity.RIGHT);
  }

  @Override
  protected void drawableStateChanged() {
    super.drawableStateChanged();
    invalidate(); // (pressed or not)
  }

  @Override
  protected void onDraw(Canvas canvas) {
    if (isTurned) {
      canvas.translate(getWidth(), 0);
      canvas.rotate(90);
    }
    canvas.scale(unit, unit);
    buttons.draw(canvas, RoundButtons.EXIT, isPressed(), WIDE - FROM_RIGHT, FROM_TOP, SIZE);
  }
}
