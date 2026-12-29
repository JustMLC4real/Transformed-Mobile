package nl.sasrt.chip;

import android.app.Activity;
import android.graphics.Bitmap;
import android.os.Handler;
import android.os.HandlerThread;
import android.view.PixelCopy;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.FrameLayout;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/**
 * A window as large as the game's, behind the menu, in which the chip test shows a picture as the game does. What the
 * device keeps of it for its screen is read back: some drivers draw well, but in a way that the screen reads wrongly.
 */
final class ChipScreen implements SurfaceHolder.Callback {
  private static final long LONGEST = 3000; // milliseconds
  private static final int TRIES = 5;
  private static final long BETWEEN_TRIES = 120;

  private final Activity activity;
  private final FrameLayout frame;
  private final CountDownLatch isMade = new CountDownLatch(1);
  private SurfaceView view;
  private volatile int width;
  private volatile int height;

  /** frame: what the menu is in. */
  ChipScreen(Activity activity, FrameLayout frame) {
    this.activity = activity;
    this.frame = frame;
  }

  // ---- on the test's thread

  /** Null when there is none in time, or it is not lying: then only the drawing is tested. */
  Surface open() {
    activity.runOnUiThread(() -> {
      view = new SurfaceView(activity);
      view.getHolder().addCallback(this);
      frame.addView(view, 0);
    });
    try {
      isMade.await(LONGEST, TimeUnit.MILLISECONDS);
    } catch (InterruptedException e) {
      Thread.currentThread().interrupt();
    }
    return width > height ? view.getHolder().getSurface() : null;
  }

  int width() {
    return width;
  }

  int height() {
    return height;
  }

  /** What is there now, or null when that can't be told: the app may have left the screen. */
  Bitmap read() {
    HandlerThread thread = new HandlerThread("chip screen");
    thread.start();
    try {
      for (int i = 0; i < TRIES; i++) {
        Bitmap picture = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        CountDownLatch isDone = new CountDownLatch(1);
        int[] outcome = {PixelCopy.ERROR_UNKNOWN};
        PixelCopy.request(view, picture, code -> {
          outcome[0] = code;
          isDone.countDown();
        }, new Handler(thread.getLooper()));
        isDone.await(LONGEST, TimeUnit.MILLISECONDS);
        if (outcome[0] == PixelCopy.SUCCESS) {
          return picture;
        }
        Thread.sleep(BETWEEN_TRIES);
      }
    } catch (InterruptedException e) {
      Thread.currentThread().interrupt();
    } catch (IllegalArgumentException e) { // (it has just gone)
      return null;
    } finally {
      thread.quitSafely();
    }
    return null;
  }

  void close() {
    activity.runOnUiThread(() -> frame.removeView(view));
  }

  // ---- from Android

  @Override
  public void surfaceCreated(SurfaceHolder holder) {
  }

  @Override
  public void surfaceChanged(SurfaceHolder holder, int format, int newWidth, int newHeight) {
    width = newWidth;
    height = newHeight;
    if (newWidth > newHeight) {
      isMade.countDown();
    }
  }

  @Override
  public void surfaceDestroyed(SurfaceHolder holder) {
    width = 0;
  }
}
