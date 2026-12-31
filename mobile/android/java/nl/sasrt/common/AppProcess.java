package nl.sasrt.common;

import android.app.ActivityManager.RunningAppProcessInfo;
import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.os.Build;
import android.os.Process;
import java.util.Collections;
import java.util.List;

/** The app's other processes, by the names that the manifest gives them. */
public final class AppProcess {
  public static final String GAME = ":game";
  public static final String CHIP_TEST = ":chip";

  private AppProcess() {
  }

  /** How its processes ended, the last one first. Android tells since version 11. */
  public static List<ApplicationExitInfo> ends(Context context) {
    return Build.VERSION.SDK_INT < 30
        ? Collections.emptyList()
        : context.getSystemService(ActivityManager.class).getHistoricalProcessExitReasons(null, 0, 0);
  }

  public static boolean isRunning(Context context, String name) {
    return find(context, name) != null;
  }

  public static void kill(Context context, String name) {
    RunningAppProcessInfo process = find(context, name);
    if (process != null) {
      Process.killProcess(process.pid);
    }
  }

  private static RunningAppProcessInfo find(Context context, String name) {
    List<RunningAppProcessInfo> processes = context.getSystemService(ActivityManager.class).getRunningAppProcesses();
    if (processes != null) {
      for (RunningAppProcessInfo process : processes) {
        if (process.processName.endsWith(name)) {
          return process;
        }
      }
    }
    return null;
  }
}
