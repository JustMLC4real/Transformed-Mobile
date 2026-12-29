package nl.sasrt.chip;

import android.app.Service;
import android.content.Intent;
import android.os.Binder;
import android.os.IBinder;
import android.os.Process;
import android.view.Surface;

/**
 * One test of the graphics chip (host/chip), in a process of its own: a chip that hangs, or a driver that crashes,
 * takes only that along. It has only the window that it is given, and is gone when the test is done.
 */
public final class ChipService extends Service {
  static final String FOLDER = "folder";
  static final String OPTIONS = "options";
  static final String SURFACE = "surface"; // (left out: only the drawing is tested)
  static final String WIDTH = "width";
  static final String HEIGHT = "height";

  static {
    System.loadLibrary("sasrt");
  }

  /** Writes what it finds in the folder: result.txt, and chip.log. */
  private static native void test(String folder, String options, Surface surface, int width, int height);

  @Override
  public int onStartCommand(Intent intent, int flags, int startId) {
    if (intent == null) {
      stopSelf();
      return START_NOT_STICKY;
    }
    String folder = intent.getStringExtra(FOLDER);
    String options = intent.getStringExtra(OPTIONS);
    Surface surface = intent.getParcelableExtra(SURFACE);
    int width = intent.getIntExtra(WIDTH, 0);
    int height = intent.getIntExtra(HEIGHT, 0);
    new Thread(() -> {
      test(folder, options, surface, width, height);
      Process.killProcess(Process.myPid()); // (the driver's options are read once: the next test needs a new process)
    }, "chip test").start();
    return START_NOT_STICKY;
  }

  @Override
  public IBinder onBind(Intent intent) {
    return new Binder(); // (nothing to ask of it)
  }
}
