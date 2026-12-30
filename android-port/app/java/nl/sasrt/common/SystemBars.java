package nl.sasrt.common;

import android.os.Build;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;

/** Android's own bars at the edges of the screen. */
public final class SystemBars {
  /** Hides them; a swipe from the edge shows them for a moment. */
  public static void hide(Window window) {
    if (Build.VERSION.SDK_INT < 30) {
      hideAsBefore(window);
      return;
    }
    window.setDecorFitsSystemWindows(false);
    WindowInsetsController bars = window.getInsetsController();
    if (bars == null) {
      return;
    }
    bars.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
    bars.hide(WindowInsets.Type.systemBars());
  }

  @SuppressWarnings("deprecation")
  private static void hideAsBefore(Window window) {
    int underThem = View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
    window.getDecorView().setSystemUiVisibility(underThem | View.SYSTEM_UI_FLAG_FULLSCREEN
        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
  }
}
