package nl.sasrt;

import android.content.Intent;
import nl.sasrt.common.AppProcess;
import nl.sasrt.game.GameActivity;

/** Starts the game, which runs in a process of its own (GameActivity). */
final class GameStarter {
  /** How long a second press on the button means the same start. */
  private static final long START_TIME = 1500;
  private static final long STEP = 50;
  private static final int MOST_STEPS = 40;

  private final LauncherActivity launcher;
  private boolean isStarting;

  GameStarter(LauncherActivity launcher) {
    this.launcher = launcher;
  }

  boolean isStarting() {
    return isStarting;
  }

  /** Also when it is not in front, or on its way. */
  boolean isRunning() {
    return isStarting || AppProcess.isRunning(launcher, AppProcess.GAME);
  }

  void start(String settings) {
    if (isStarting) {
      return;
    }
    isStarting = true;
    onceStopped(() -> { // (a game that still runs has its old settings)
      launcher.startActivity(new Intent(launcher, GameActivity.class).putExtra(GameActivity.OPTIONS, settings));
      launcher.later.postDelayed(() -> isStarting = false, START_TIME);
    });
  }

  /** Stops the game if it still runs, and does this once it does not run any more. */
  void onceStopped(Runnable then) {
    waitUntilStopped(then, 0);
  }

  private void waitUntilStopped(Runnable then, int step) {
    boolean isThere = AppProcess.isRunning(launcher, AppProcess.GAME);
    if (isThere && step == 0) {
      AppProcess.kill(launcher, AppProcess.GAME);
    }
    if (isThere && step < MOST_STEPS) {
      launcher.later.postDelayed(() -> waitUntilStopped(then, step + 1), STEP);
    } else {
      then.run();
    }
  }
}
