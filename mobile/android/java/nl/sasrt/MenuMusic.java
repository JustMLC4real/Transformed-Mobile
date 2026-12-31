package nl.sasrt;

import android.app.ActivityManager.AppTask;
import android.app.ActivityManager.RecentTaskInfo;
import android.app.ActivityManager;
import android.os.PowerManager;
import nl.sasrt.menu.MenuView;
import nl.sasrt.sound.Sound;

/** Which music the start screen has, and when it is to be heard. */
final class MenuMusic {
  private static final long LOOK_AGAIN = 250;

  private final LauncherActivity launcher;
  /** Android's own screen to choose a file or folder is in front. */
  private boolean isChoosing;

  MenuMusic(LauncherActivity launcher) {
    this.launcher = launcher;
  }

  /**
   * The music of where the player is: the game's whole loading music while the files are copied, the music of its
   * options at Settings, the device test and Files, and as long as the files are not there.
   */
  private String current() {
    if (launcher.menu().status.copying != null) {
      return Sound.MUSIC_COPYING;
    }
    MenuView.Page page = launcher.menu().page();
    boolean isOptions = page == MenuView.Page.SETTINGS || page == MenuView.Page.TEST || page == MenuView.Page.FILES
        || page == MenuView.Page.MODS || page == MenuView.Page.MOD
        || !launcher.files().isReady();
    return isOptions ? Sound.MUSIC_OPTIONS : Sound.MUSIC_MENU;
  }

  void start() {
    Sound.on(launcher.getFilesDir(), launcher.files().folder, current());
  }

  /** Changes to the music of where the player is now. */
  void turn() {
    Sound.turnTo(current());
  }

  void onResume() {
    isChoosing = false;
    start();
  }

  void onPause() {
    if (isChoosing) {
      stopOnceGone();
    } else {
      Sound.off();
    }
  }

  /** The next time that the start screen is not in front is for choosing a file or folder. */
  void keepOnWhileChoosing() {
    isChoosing = true;
  }

  /** The music goes on while the player chooses, but not any longer than that screen is to be seen. */
  private void stopOnceGone() {
    if (!isChoosing) {
      return;
    }
    if (isTaskVisible()) {
      launcher.later.postDelayed(this::stopOnceGone, LOOK_AGAIN);
    } else {
      isChoosing = false;
      Sound.off();
    }
  }

  /**
   * Whether this app's task is in front, with the screen to choose on top of it (Android tells it only in the task's
   * description; without that: no).
   */
  private boolean isTaskVisible() {
    if (!launcher.getSystemService(PowerManager.class).isInteractive()) {
      return false;
    }
    for (AppTask task : launcher.getSystemService(ActivityManager.class).getAppTasks()) {
      RecentTaskInfo info = task.getTaskInfo();
      if (info.taskId == launcher.getTaskId()) {
        return info.toString().contains(" isVisible=true ");
      }
    }
    return false;
  }
}
