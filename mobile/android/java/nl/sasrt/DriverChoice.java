package nl.sasrt;

import android.net.Uri;
import nl.sasrt.common.VideoDriver;
import nl.sasrt.common.Words;
import nl.sasrt.files.PlayerDriver;

/**
 * Lets the player choose a graphics driver, and goes back to the device's own when the game does not get going with it.
 * Also tells when the device's own is too old for the game.
 */
final class DriverChoice {
  private final LauncherActivity launcher;
  private final PlayerDriver driver;

  DriverChoice(LauncherActivity launcher) {
    this.launcher = launcher;
    driver = new PlayerDriver(launcher.getApplicationContext());
  }

  private static String say(String english, Object... with) {
    return Words.say(english, with);
  }

  private void openChooser() {
    launcher.openChooser(LauncherActivity.anyFile(), LauncherActivity.CHOOSE_DRIVER);
  }

  private void use(boolean on) {
    driver.use(on);
    launcher.menu().invalidate();
  }

  /** What the player can do with it now. */
  void ask() {
    String about = say("Another graphics driver can make the game faster, or let it run at all. They are made for certain chips, such as Turnip for an Adreno (Snapdragon) or PanVK for a Mali. If it does not work, the game goes back to this device's own.");
    if (!driver.isThere()) {
      launcher.menu().ask(
          say("GRAPHICS DRIVER"), about, new String[] {say("CHOOSE A FILE"), say("BACK")}, this::openChooser);
      return;
    }
    boolean isUsed = driver.isUsed();
    String other = isUsed ? say("USE THIS DEVICE'S OWN") : say("USE %s", driver.name());
    launcher.menu().ask(say("GRAPHICS DRIVER"), about, new String[] {other, say("CHOOSE ANOTHER"), say("BACK")},
        () -> use(!isUsed), this::openChooser);
  }

  void take(Uri chosen) {
    launcher.keepScreenOn(true);
    new Thread(() -> {
      String problem = driver.take(chosen);
      launcher.later.post(() -> {
        launcher.keepScreenOn(false);
        if (problem != null) {
          launcher.menu().ask(say("GRAPHICS DRIVER"), problem, new String[] {say("CHOOSE ANOTHER"), say("BACK")},
              this::openChooser);
        } else {
          launcher.menu().ask(say("GRAPHICS DRIVER"), say("The game now uses %s.", driver.name()),
              new String[] {say("OK")}, launcher::begin);
        }
      });
    }).start();
  }

  /** Whether the last start failed on the player's driver; the player is told, and the device's own is used again. */
  boolean tellFailure() {
    if (launcher.isGameRunning() || !driver.hasFailed()) {
      return false;
    }
    launcher.menu().ask(say("DRIVER DOES NOT WORK"),
        say("The game did not get going with %s. It now uses this device's own graphics driver again.", driver.name()),
        new String[] {say("OK"), say("CHOOSE ANOTHER")}, launcher::begin, this::openChooser);
    return true;
  }

  /**
   * Whether the game can't run with the device's own driver and there is no other. Nothing is copied or offered then:
   * all there is to do is to choose a driver, or to close the app.
   */
  boolean isOwnTooOld() {
    String version = driver.isUsed() ? null : VideoDriver.tooOld(launcher);
    if (version == null) {
      return false;
    }
    String text = version.isEmpty()
        ? say("The game needs Vulkan 1.1, and the graphics driver of this device does not have Vulkan. So it cannot run here.")
        : say("The game needs Vulkan 1.1. The graphics driver of this device only has Vulkan %s, so it cannot run here.",
            version);
    if (PlayerDriver.isPossible() && PlayerDriver.isKnownChip()) {
      launcher.menu().ask(say("DEVICE NOT SUPPORTED"),
          text + "\n\n" + say("Another graphics driver may change that, such as Turnip for an Adreno (Snapdragon) or PanVK for a Mali."),
          new String[] {say("CHOOSE A DRIVER"), say("CLOSE")}, this::openChooser, launcher::finish);
    } else {
      launcher.menu().ask(say("DEVICE NOT SUPPORTED"), text, new String[] {say("OK")}, launcher::finish);
    }
    return true;
  }
}
