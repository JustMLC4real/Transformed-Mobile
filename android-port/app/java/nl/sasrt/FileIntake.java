package nl.sasrt;

import android.net.Uri;
import nl.sasrt.common.Words;
import nl.sasrt.files.GameFiles;
import nl.sasrt.menu.MenuStatus;
import nl.sasrt.menu.MenuView;
import nl.sasrt.menu.SlotMachine;

/** Looks at the files that the player chose and copies them, while the start screen shows how it goes. */
final class FileIntake {
  private static final long LOOK_AGAIN = 50;

  private final LauncherActivity launcher;

  FileIntake(LauncherActivity launcher) {
    this.launcher = launcher;
  }

  /** Sees whether this is one of the two versions of the game. */
  void look(Uri chosen, boolean isFolder) {
    MenuStatus status = launcher.menu().status;
    if (status.copying != null || status.looking != null) {
      return;
    }
    status.problem = null;
    status.looking = Words.say("Looking at what you chose...");
    launcher.menu().show(MenuView.Page.FILES);
    launcher.keepScreenOn(true);
    new Thread(() -> {
      String problem = launcher.files().look(chosen, isFolder);
      launcher.later.post(() -> {
        launcher.keepScreenOn(false);
        MenuView menu = launcher.menu();
        menu.status.looking = null;
        menu.status.problem = problem;
        menu.invalidate();
      });
    }).start();
  }

  void copy() {
    showStart(false);
    new Thread(() -> {
      String problem = launcher.files().take(new CopyProgress());
      launcher.later.post(() -> finish(problem));
    }).start();
  }

  /** Brings the game to its other place. */
  void move() {
    showStart(true);
    new Thread(() -> {
      String problem = launcher.files().moveToOtherPlace(new CopyProgress());
      launcher.later.post(() -> finishMove(problem));
    }).start();
  }

  private void showStart(boolean isMoving) {
    MenuStatus status = launcher.menu().status;
    status.problem = null;
    status.isMoving = isMoving;
    status.copied = 0;
    status.copying = Words.say("Getting ready...");
    launcher.menu().show(MenuView.Page.FILES);
    launcher.keepScreenOn(true);
  }

  private void finishMove(String problem) {
    if (launcher.isDestroyed()) {
      return;
    }
    launcher.keepScreenOn(false);
    launcher.lookForFiles();
    MenuView menu = launcher.menu();
    menu.rest();
    menu.status.problem = problem;
    menu.show(MenuView.Page.FILES);
  }

  /** Is told of the progress on the copying's thread, and shows it on the screen's. */
  private final class CopyProgress implements GameFiles.Progress {
    @Override
    public void at(String what, long bytes, long of) {
      launcher.later.post(() -> {
        MenuView menu = launcher.menu();
        menu.status.copying = of > 0 ? Words.say("%s   %s of %s MB", what, bytes >> 20, of >> 20) : what;
        menu.status.copied = of > 0 ? (float) bytes / of : 1;
        menu.invalidate();
      });
    }

    @Override
    public void hasLook() {
      launcher.later.post(FileIntake.this::takeOnLook);
    }

    @Override
    public void hasSound() {
      launcher.later.post(() -> {
        if (launcher.hasWindowFocus()) {
          launcher.music().start();
        }
      });
    }
  }

  /** The game's own pictures and letters are there: the same screen again, now with those. */
  private void takeOnLook() {
    MenuView plain = launcher.menu();
    if (!plain.isPlain() || launcher.isDestroyed()) {
      return;
    }
    launcher.makeMenu();
    MenuView menu = launcher.menu();
    menu.status.copying = plain.status.copying;
    menu.status.copied = plain.status.copied;
    menu.showCopying(plain.usesPad());
  }

  /** The copying is over: null, or what went wrong. */
  private void finish(String problem) {
    MenuView menu = launcher.menu();
    SlotMachine slotMachine = menu.slotMachine;
    if (slotMachine != null && slotMachine.closeAndIsBusy() && !launcher.isDestroyed()) {
      launcher.later.postDelayed(() -> finish(problem), LOOK_AGAIN); // (the last coin gets its turn)
      return;
    }
    launcher.keepScreenOn(false);
    menu.status.copying = null;
    menu.status.isFetchingUpdate = false;
    menu.status.problem = problem;
    if (slotMachine != null) {
      slotMachine.leave();
    }
    menu.rest();
    if (problem == null) {
      launcher.takeIconOr(this::openMenu); // (while it is taken, this screen and the loading music go on)
    } else {
      menu.show(MenuView.Page.FILES);
    }
  }

  /** The start screen anew, with all that was made of the files. */
  private void openMenu() {
    launcher.makeMenu();
    launcher.menu().rest();
    boolean isAllThere = !launcher.files().art.lacksTouch(); // (else that page says what is not)
    launcher.menu().show(isAllThere ? MenuView.Page.HOME : MenuView.Page.FILES);
    launcher.offerFirstTest();
  }
}
