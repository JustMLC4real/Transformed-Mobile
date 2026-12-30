package nl.sasrt;

import android.content.Intent;
import android.net.Uri;
import android.provider.Settings;
import nl.sasrt.common.Words;
import nl.sasrt.menu.MenuView;

/** Android lets an app install only after the player has turned that on in its settings, once for each app. */
final class InstallPermission {
  private final LauncherActivity launcher;
  /** What to do once it is on. */
  private Runnable whenAllowed;
  private boolean isDoneAnyway;

  InstallPermission(LauncherActivity launcher) {
    this.launcher = launcher;
  }

  boolean isGiven() {
    return launcher.getPackageManager().canRequestPackageInstalls();
  }

  /** Does this when it is allowed; if it isn't yet, it is explained first. */
  void explainAndDo(String title, Runnable action) {
    if (isGiven()) {
      action.run();
      return;
    }
    launcher.menu().ask(title,
        Words.say("Android first has to allow this app to install something. Turn on the switch and go back."),
        new String[] {Words.say("GO ON"), Words.say("LATER")}, () -> openSettings(action));
  }

  /** Goes straight to Android's switch; what to do there is said over it. */
  void askAndDo(Runnable action) {
    askAndDo(action, false);
  }

  /** The same. isAnyway: it is also done when the player leaves the switch off. */
  void askAndDo(Runnable action, boolean isAnyway) {
    if (isGiven()) {
      action.run();
      return;
    }
    openSettings(action);
    isDoneAnyway = isAnyway;
    launcher.showOverAll(Words.say("Turn on the switch and go back."));
  }

  private void openSettings(Runnable action) {
    whenAllowed = action;
    isDoneAnyway = false;
    Uri thisApp = Uri.parse("package:" + launcher.getPackageName());
    launcher.startActivityForResult(
        new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, thisApp), LauncherActivity.ALLOW_INSTALLING);
  }

  /** The player is back from Android's settings. */
  void onAnswer() {
    Runnable action = whenAllowed;
    whenAllowed = null;
    MenuView menu = launcher.menu();
    if (isGiven() || isDoneAnyway) {
      if (action != null) {
        action.run();
      }
    } else if (menu.page() == MenuView.Page.FILES) {
      menu.status.problem =
          Words.say("Android first has to allow this app to install something. Turn on the switch and go back.");
      menu.invalidate();
    }
  }
}
