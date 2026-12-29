package nl.sasrt;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.SharedPreferences;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.List;
import nl.sasrt.common.AppProcess;
import nl.sasrt.common.Words;
import nl.sasrt.install.Updater;

/**
 * Offers to report what went wrong in the last game: it crashed, or it noticed something itself
 * (host/app/play_watch.cpp). Each kind is told once in a version of the app, and nothing is sent.
 */
public final class TroubleOffer {
  /** Until Android has written down how the game ended. */
  private static final long WAIT = 800; // milliseconds
  private static final String LAST_END = "lastEnd";
  private static final String CRASH = "crash";
  private static final String MEMORY = "memory";
  private static final String NO_PICTURE = "nopicture"; // (play_watch.cpp)

  private final LauncherActivity launcher;
  private final LogTransfer logTransfer;
  private final SharedPreferences told;
  private final File noticed;

  TroubleOffer(LauncherActivity launcher, LogTransfer logTransfer) {
    this.launcher = launcher;
    this.logTransfer = logTransfer;
    told = launcher.getSharedPreferences("trouble", Context.MODE_PRIVATE);
    noticed = noticed(launcher);
  }

  /** For the game: where it writes what it noticed. */
  public static File noticed(Context context) {
    return new File(context.getFilesDir(), "noticed.txt");
  }

  /** When the start screen comes back. */
  void offerSoon() {
    launcher.later.postDelayed(() -> {
      if (launcher.isAtRest() && !launcher.isGameRunning()) {
        tell(take());
      }
    }, WAIT);
  }

  /** The kind of trouble there was since the last time that this was asked, or null. */
  String take() {
    String trouble = endOfGame();
    try {
      List<String> lines = Files.readAllLines(noticed.toPath());
      if (!lines.isEmpty()) {
        trouble = lines.get(0);
      }
    } catch (IOException e) { // (there is none: nothing was noticed)
    }
    noticed.delete();
    return trouble;
  }

  private String endOfGame() {
    long last = told.getLong(LAST_END, 0);
    for (ApplicationExitInfo end :
        launcher.getSystemService(ActivityManager.class).getHistoricalProcessExitReasons(null, 0, 0)) {
      if (!end.getProcessName().endsWith(AppProcess.GAME)) {
        continue;
      }
      told.edit().putLong(LAST_END, end.getTimestamp()).apply();
      boolean wasInFront = end.getImportance() == ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND;
      return end.getTimestamp() > last && wasInFront ? kindOf(end) : null; // (the last one comes first)
    }
    return null;
  }

  private static String kindOf(ApplicationExitInfo end) {
    switch (end.getReason()) {
      case ApplicationExitInfo.REASON_EXIT_SELF: // (after a crash, too: host/crash_report.cpp)
        return end.getStatus() == 0 ? null : CRASH;
      case ApplicationExitInfo.REASON_CRASH:
      case ApplicationExitInfo.REASON_CRASH_NATIVE:
      case ApplicationExitInfo.REASON_ANR:
        return CRASH;
      case ApplicationExitInfo.REASON_LOW_MEMORY:
        return MEMORY;
      default:
        return null;
    }
  }

  private void tell(String trouble) {
    String version = Updater.version(launcher);
    if (trouble == null || version.equals(told.getString(trouble, ""))) {
      return;
    }
    told.edit().putString(trouble, version).apply();
    if (trouble.equals(MEMORY)) {
      launcher.tell(Words.say("THE GAME WAS CLOSED"),
          Words.say(
              "Android closed the game because the memory was full. Close other apps first, or choose a lower level."));
      return;
    }
    String what = Words.say(
        trouble.equals(NO_PICTURE) ? "The game had no picture last time." : "The game crashed or froze last time.");
    launcher.menu().ask(Words.say("SOMETHING WENT WRONG"),
        what + " " + Words.say("Save the log, then you can report it on GitHub."),
        new String[] {Words.say("SAVE LOG"), Words.say("LATER")}, logTransfer::offer);
  }
}
