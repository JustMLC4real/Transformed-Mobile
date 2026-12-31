package nl.sasrt.common;

import android.app.Activity;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.graphics.Point;
import android.graphics.Rect;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.view.Display;

/**
 * The app's picture always lies on its side. On a phone Android turns the screen for an app that asks for it. On a
 * large screen (a tablet, a phone that was folded open) it may not: held upright, it would show the app small, in the
 * middle. There the app takes the screen as it is, and turns its own picture by a quarter: x goes down the screen and y
 * to the left.
 */
public final class Lying {
  /** From this width on, in dp, Android doesn't turn the screen for an app. */
  private static final int LARGE = 600;

  public static boolean isLarge(Activity activity) {
    Context wholeScreen = activity.getApplicationContext().createDisplayContext(screen(activity));
    return wholeScreen.getResources().getConfiguration().smallestScreenWidthDp >= LARGE;
  }

  /** Asks for what suits the screen: from onCreate, and when the screen has become another one. */
  public static void ask(Activity activity) {
    activity.setRequestedOrientation(isLarge(activity) ? ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR
                                                       : ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
  }

  /** The screen itself, not the part of it that Android has given the app. */
  public static Display screen(Activity activity) {
    return activity.getApplicationContext().getSystemService(DisplayManager.class).getDisplay(Display.DEFAULT_DISPLAY);
  }

  /** The size of what the app has of the screen. */
  public static Point window(Activity activity) {
    Point size = new Point();
    if (Build.VERSION.SDK_INT >= 30) {
      Rect bounds = activity.getWindowManager().getCurrentWindowMetrics().getBounds();
      size.set(bounds.width(), bounds.height());
    } else {
      screen(activity).getRealSize(size);
    }
    return size;
  }

  /** The screen's size as a text, the same whichever way it is held. */
  public static String size(Activity activity) {
    Point size = new Point();
    screen(activity).getRealSize(size);
    return Math.max(size.x, size.y) + "x" + Math.min(size.x, size.y);
  }
}
