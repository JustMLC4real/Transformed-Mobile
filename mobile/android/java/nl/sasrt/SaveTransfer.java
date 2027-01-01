package nl.sasrt;

import android.content.Intent;
import android.net.Uri;
import java.io.IOException;
import nl.sasrt.common.Words;
import nl.sasrt.files.SaveFile;

/** The player's progress as a file (SaveFile): put somewhere, taken from there or deleted, with what has to be asked. */
final class SaveTransfer {
  private final LauncherActivity launcher;
  private final GameStarter gameStarter;

  SaveTransfer(LauncherActivity launcher, GameStarter gameStarter) {
    this.launcher = launcher;
    this.gameStarter = gameStarter;
  }

  private static String failure(Exception e) {
    return Words.say("That did not work: %s", e.getMessage());
  }

  // ---- out

  void offerExport() {
    if (!new SaveFile(launcher).exists()) {
      launcher.tell(Words.say("EXPORT SAVE"), Words.say("There is no progress on this device yet."));
      return;
    }
    Intent newFile = new Intent(Intent.ACTION_CREATE_DOCUMENT)
                         .addCategory(Intent.CATEGORY_OPENABLE)
                         .setType("application/octet-stream")
                         .putExtra(Intent.EXTRA_TITLE, SaveFile.NAME);
    launcher.openChooser(newFile, LauncherActivity.EXPORT_SAVE);
  }

  void exportTo(Uri file) {
    new Thread(() -> {
      String end;
      try {
        new SaveFile(launcher).export(launcher, file);
        end = Words.say("Your progress is in the file. Load it on another device with LOAD SAVE.");
      } catch (IOException | RuntimeException e) {
        end = failure(e);
      }
      String told = end;
      launcher.later.post(() -> launcher.tell(Words.say("EXPORT SAVE"), told));
    }).start();
  }

  // ---- in

  void offerImport() {
    if (!new SaveFile(launcher).hasPrevious()) {
      chooseFile();
      return;
    }
    launcher.menu().ask(Words.say("LOAD SAVE"),
        Words.say("Choose a file, or get back the progress that you last replaced or deleted."),
        new String[] {Words.say("CHOOSE FILE"), Words.say("GET PREVIOUS ONE BACK"), Words.say("BACK")},
        this::chooseFile, () -> replaceBy(null));
  }

  private void chooseFile() {
    launcher.openChooser(LauncherActivity.anyFile(), LauncherActivity.IMPORT_SAVE);
  }

  void importFrom(Uri file) {
    new Thread(() -> {
      byte[] read = null;
      String problem = null;
      try {
        read = SaveFile.read(launcher, file);
        if (read == null) {
          problem =
              Words.say("This file is not a save of this game, or it is damaged. A save is called %s.", SaveFile.NAME);
        }
      } catch (IOException | RuntimeException e) {
        problem = failure(e);
      }
      byte[] save = read;
      String told = problem;
      launcher.later.post(() -> {
        if (told != null) {
          launcher.tell(Words.say("LOAD SAVE"), told);
        } else {
          offerToReplaceBy(save);
        }
      });
    }).start();
  }

  private void offerToReplaceBy(byte[] save) {
    if (launcher.isDestroyed()) {
      return;
    }
    if (!new SaveFile(launcher).exists()) {
      replaceBy(save);
      return;
    }
    launcher.menu().ask(Words.say("LOAD SAVE"),
        Words.say(
            "This takes the place of the progress on this device. You can get that back later with the same button."),
        new String[] {Words.say("LOAD"), Words.say("BACK")}, () -> replaceBy(save));
  }

  /** By this save, or by the previous one when it is null. */
  private void replaceBy(byte[] save) {
    change(Words.say("LOAD SAVE"), Words.say("Your progress is loaded. It is there when you start the game."), file -> {
      if (save == null) {
        file.restorePrevious();
      } else {
        file.replaceBy(save);
      }
    });
  }

  // ---- away

  void offerToDelete() {
    if (!new SaveFile(launcher).isAnyThere()) {
      launcher.tell(Words.say("DELETE SAVE"), Words.say("There is no progress on this device yet."));
      return;
    }
    launcher.menu().ask(Words.say("DELETE YOUR SAVE?"),
        Words.say("You start the game from the beginning. LOAD SAVE can bring back the last save that you deleted."),
        new String[] {Words.say("DELETE"), Words.say("KEEP IT")},
        () -> change(Words.say("DELETE SAVE"),
            Words.say("Your progress is deleted. The game starts from the beginning."), SaveFile::delete));
  }

  // ---- both

  private interface Change {
    void make(SaveFile file) throws IOException;
  }

  /** Once the game has stopped: it would write its own progress over it. */
  private void change(String title, String done, Change change) {
    gameStarter.onceStopped(() -> new Thread(() -> {
      String end = done;
      try {
        change.make(new SaveFile(launcher));
      } catch (IOException | RuntimeException e) {
        end = failure(e);
      }
      String told = end;
      launcher.later.post(() -> launcher.tell(title, told));
    }).start());
  }
}
