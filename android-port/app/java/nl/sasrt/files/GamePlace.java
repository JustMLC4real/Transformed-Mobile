package nl.sasrt.files;

import android.content.Context;
import android.os.Environment;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import nl.sasrt.common.SafeFiles;

/**
 * Where the game's files are: in the device itself, or on an SD card when the player chose that. On both it is the
 * folder that Android gives the app there, which goes when the app is removed. All else that the app keeps, and the
 * logs, is always in the device itself.
 */
public final class GamePlace {
  /** Has the folder on the card, when the game is there. */
  private static final String ON_CARD = "game_on_card.txt";

  private final Context context;

  public GamePlace(Context context) {
    this.context = context;
  }

  /** The app's folder that the player can see too; the game's files are in it unless they are on a card. */
  public static File inside(Context context) {
    return context.getExternalFilesDir(null);
  }

  /**
   * Options that go before those of every start, for testing: options.txt, one or more on a line. "" without that
   * file.
   */
  public static String standingOptions(Context context) {
    try {
      byte[] text = Files.readAllBytes(new File(inside(context), "options.txt").toPath());
      return new String(text, StandardCharsets.UTF_8).trim().replaceAll("\\s+", " ") + " ";
    } catch (IOException e) {
      return "";
    }
  }

  /** Where the game's files are, or are to come. Its card may be out of the device: see isGone. */
  public File folder() {
    File onCard = keptCard();
    return onCard == null ? inside(context) : onCard;
  }

  public boolean isOnCard() {
    return keptCard() != null;
  }

  /** The game is on a card that is not in the device now. */
  public boolean isGone() {
    File onCard = keptCard();
    return onCard != null && !isThere(onCard);
  }

  /** The app's folder on the card that is in the device now, or null. */
  public File card() {
    for (File folder : context.getExternalFilesDirs(null)) {
      if (folder != null && isThere(folder) && Environment.isExternalStorageRemovable(folder)) {
        return folder;
      }
    }
    return null;
  }

  /** From now on the game's files are there; null: in the device itself. */
  void keep(File onCard) throws IOException {
    if (onCard == null) {
      mark().delete();
    } else {
      SafeFiles.write(mark(), onCard.getPath().getBytes(StandardCharsets.UTF_8));
    }
  }

  private static boolean isThere(File folder) {
    return Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState(folder));
  }

  private File mark() {
    return new File(context.getFilesDir(), ON_CARD);
  }

  private File keptCard() {
    try {
      return mark().isFile() ? new File(new String(Files.readAllBytes(mark().toPath()), StandardCharsets.UTF_8)) : null;
    } catch (IOException e) {
      return null;
    }
  }
}
