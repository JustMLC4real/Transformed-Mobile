package nl.sasrt;

import android.util.Log;
import nl.sasrt.common.Words;
import nl.sasrt.install.AppInstaller;
import nl.sasrt.install.Own;
import nl.sasrt.install.Updater;
import nl.sasrt.menu.MenuView;

/**
 * Once the game's files are there: replaces the app by the one with the icon of the player's iOS version, or without one,
 * of the PC version (Own). Android closes the app for it, and the player opens it again.
 *
 * <p>With an iOS version the player can't go on without: as long as the app that runs is not that one, each start ends
 * here. The PC version's icon waits until Android lets this app install.
 */
final class IconTaker {
  /** The time to read what is said before the app closes. */
  private static final long READING = 5000;

  private final LauncherActivity launcher;
  private final InstallPermission permission;
  private final boolean hasIos;

  IconTaker(LauncherActivity launcher, InstallPermission permission, boolean hasIos) {
    this.launcher = launcher;
    this.permission = permission;
    this.hasIos = hasIos;
  }

  /** Otherwise: what to do when there is nothing to replace. */
  void takeOr(Runnable otherwise) {
    boolean mayWait = !hasIos && !permission.isGiven();
    if (mayWait || !Own.isPossible(launcher)) {
      otherwise.run();
      return;
    }
    MenuView menu = launcher.menu();
    menu.status.isTakingIcon = true;
    menu.status.copied = 1;
    menu.status.copying = Words.say("Everything is ready");
    menu.showCopying(menu.usesPad());
    if (permission.isGiven()) {
      launcher.keepScreenOn(true);
      launcher.later.postDelayed(this::install, READING);
    } else {
      letPlayerInstall();
    }
  }

  /** Shows the button for it. */
  private void letPlayerInstall() {
    MenuView menu = launcher.menu();
    menu.status.install = () -> permission.askAndDo(this::install);
    menu.invalidate();
  }

  private void install() {
    if (launcher.isDestroyed()) {
      return;
    }
    MenuView menu = launcher.menu();
    menu.status.install = null;
    menu.status.problem = null;
    menu.invalidate();
    launcher.keepScreenOn(true);
    new Thread(() -> {
      Updater.installOwn(launcher.getApplicationContext(), end -> launcher.later.post(() -> onInstaller(end)));
    }).start();
  }

  /** What Android's installer says (AppInstaller). When it worked, this app is gone by then. */
  private void onInstaller(String end) {
    if (launcher.isDestroyed()) {
      return;
    }
    if (end == AppInstaller.IS_ASKING) {
      letPlayerInstall(); // (under Android's question: who leaves that and comes back, can have it asked again)
      return;
    }
    if (end.equals(AppInstaller.IS_THERE)) {
      return;
    }
    Log.w("sasrt", "the icon: " + end);
    launcher.keepScreenOn(false);
    launcher.menu().status.problem = Words.say("The app was not installed.");
    letPlayerInstall();
  }
}
