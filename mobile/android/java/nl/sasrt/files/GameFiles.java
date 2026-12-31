package nl.sasrt.files;

import android.content.Context;
import android.net.Uri;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import nl.sasrt.common.Words;
import nl.sasrt.game.Image;
import nl.sasrt.install.Own;

/**
 * The game's files, out of the player's own copies: the PC version, which is copied, and the iOS version, of which
 * only the touch buttons and the race screen are taken. Tells what is there, looks at what the player chooses
 * (PcVersion, IosVersion), and has it copied (FileCopier).
 */
public final class GameFiles {
  /** How far the copying is. */
  public interface Progress {
    /** The file that is copied now, or what is made, and how far all files together are. */
    void at(String what, long bytes, long of);

    /** The start screen's pictures are there. */
    void hasLook();

    /** And its sound. */
    void hasSound();
  }

  /** Marks an .ipa in the game's folder that needs no other look; its size comes after it. */
  private static final String IPA_SEEN = "ipa_seen.";

  /** The end of the names of the files with speech, by the game's number of the language. */
  private static final String[] SPEECH = {"Eng", "Fra", "Ger", "Ita", "Spa"};

  private final Context context;
  public final GamePlace place;
  public final File folder;
  public final Art art;
  private final List<Supply> open = new ArrayList<>();

  /** The player's own copies go once all of them is here. */
  public boolean deletesCopies;

  /** What was chosen and still has to be taken, by the name it gets here; null when there is none. */
  Map<String, SuppliedFile> pc;
  Map<String, SuppliedFile> ios;
  private boolean isIconKnown;
  /** The one in the game's folder that was taken for the iOS version, or null. */
  private File foundIpa;

  public GameFiles(Context context) {
    this.context = context;
    place = new GamePlace(context);
    folder = place.folder();
    art = new Art(context);
    try {
      File program = new File(folder, PcVersion.PROGRAM);
      if (program.isFile()) {
        Packs.takeKey(program);
      }
      for (String pack : PcVersion.PACKS) {
        dropWrongList(pack); // (up to 1.14 they were copied without a look at this)
      }
    } catch (IOException e) {
      // it stays: the game tells what is wrong with it
    }
  }

  // ---- what is there

  /** The first of the PC version's files that is not there, or null. */
  public String missing() {
    for (String name : PcVersion.NEEDED) {
      if (!new File(folder, name).isFile()) {
        return name;
      }
    }
    return null;
  }

  /** Deletes the list of a pack when it is of another version, so that it counts as missing; whether it was. */
  boolean dropWrongList(String pack) throws IOException {
    File list = new File(folder, pack + Packs.LIST);
    return Packs.canReadLists() && list.isFile() && !PcVersion.isRightList(pack, Files.readAllBytes(list.toPath())) && list.delete();
  }

  /** Where the pictures of the touch buttons are, of one of the two layouts: made the first time. Null: it can't be done. */
  public File touchButtons(boolean isWindows) throws IOException {
    return art.touchButtons(isWindows, new File(folder, "Data"));
  }

  /** Whether the game can start. */
  public boolean isReady() {
    return missing() == null && art.hasMenu() && (art.hasTouch() || art.lacksTouch() || !art.hasIos());
  }

  /** Whether the player's files are here, though an update may want to make something of them again. */
  public boolean isComplete() {
    return missing() == null;
  }

  /** Whether the speech in a language is there (by the game's number of it); the game can do with the English. */
  public boolean hasSpeech(int language) {
    return new File(folder, "Data/sound/Streams" + SPEECH[language] + ".pck").isFile();
  }

  boolean isRightProgram(File program) throws IOException {
    return isRightProgram(context, Files.readAllBytes(program.toPath()));
  }

  static boolean isRightProgram(Context context, byte[] program) throws IOException {
    return Image.fits(context, program) && Packs.areKeysIn(program);
  }

  // ---- what the player chose

  public boolean isPcChosen() {
    return pc != null;
  }

  public boolean isIosChosen() {
    return ios != null;
  }

  /**
   * Whether the app will be replaced after the copying, by the one with the icon of what was chosen (IconTaker): that of
   * the iOS version, or the PC version's when there is none yet.
   */
  public boolean willTakeIcon() {
    return ios != null && isIconKnown || (pc != null || ios != null) && !Own.isRunning(context);
  }

  /** Whether there is something to copy, and nothing is lacking after that. */
  public boolean canCopy() {
    return pc != null || ios != null && missing() == null;
  }

  /** Looks for either version, or both, in a folder or a file; says what is wrong, or null. */
  public String look(Uri uri, boolean isFolder) {
    try {
      Supply supply = isFolder ? Supply.ofFolder(context, uri) : Supply.ofFile(context, uri);
      open.add(supply);
      Map<String, SuppliedFile> pcFound = PcVersion.find(supply.files);
      Map<String, SuppliedFile> iosFound = IosVersion.find(supply.files);
      if (pcFound == null || iosFound == null) {
        openInner(supply, pcFound == null && iosFound == null);
        if (pcFound == null) {
          pcFound = PcVersion.find(supply.files);
        }
        if (iosFound == null) {
          iosFound = IosVersion.find(supply.files);
        }
      }
      if (pcFound == null && iosFound == null) {
        return Words.say("This is not the PC version or the iOS version of Sonic & All-Stars Racing Transformed.");
      }
      return choose(pcFound, iosFound);
    } catch (IOException | RuntimeException e) {
      return Words.say("That did not work: %s", e.getMessage());
    }
  }

  /**
   * Takes an .ipa that the player has put in the game's folder as if it was chosen, when there are no touch buttons yet;
   * whether there was one. One that is no good, or that was used before, is left alone.
   */
  public boolean findIos() {
    File[] files = art.hasTouch() ? null : folder.listFiles(file -> file.getName().matches("(?i).*\\.ipa"));
    for (File file : files == null ? new File[0] : files) {
      if (seenMark(file).exists()) {
        continue;
      }
      look(Uri.fromFile(file), false);
      if (ios != null) {
        foundIpa = file;
        return true;
      }
      markSeen(file);
    }
    return false;
  }

  /** By its size: a file that was still being copied, or another one, is looked at again. */
  private File seenMark(File ipa) {
    return new File(context.getFilesDir(), IPA_SEEN + ipa.length());
  }

  private void markSeen(File ipa) {
    try {
      seenMark(ipa).createNewFile();
    } catch (IOException e) {
      Log.w("sasrt", "can't mark an .ipa", e); // (then it is looked at again at the next start)
    }
  }

  /** What is packed in the supply; that it can't be opened matters only when nothing else was found. */
  private static void openInner(Supply supply, boolean isNeeded) throws IOException {
    try {
      supply.openInner();
    } catch (IOException e) {
      if (isNeeded) {
        throw e;
      }
    }
  }

  /** Takes over what is good of the two; says what is wrong with the other, or null. */
  private String choose(Map<String, SuppliedFile> pcFound, Map<String, SuppliedFile> iosFound) throws IOException {
    String pcProblem = pcFound == null ? null : PcVersion.problem(context, pcFound, folder);
    boolean isPcGood = pcFound != null && pcProblem == null;
    if (isPcGood) {
      pc = pcFound;
    }
    String iosProblem = iosFound == null ? null : IosVersion.problem(iosFound);
    boolean isIosGood = iosFound != null && iosProblem == null;
    if (isIosGood) {
      ios = iosFound;
      isIconKnown = IosVersion.isIconKnown(context, ios);
    }
    return pcProblem != null ? pcProblem : iosProblem;
  }

  /** What was chosen is not read any more. */
  void closeChosen() {
    for (Supply supply : open) {
      supply.close();
    }
    open.clear();
  }

  /** Forgets what was chosen. */
  void drop() {
    closeChosen();
    pc = null;
    ios = null;
  }

  // ---- another place for them

  /** Whether the player can choose a place: there is a card, or the game is on one. */
  public boolean hasOtherPlace() {
    return place.isOnCard() || place.card() != null;
  }

  /** How much the game takes where it is now; 0 when it isn't there. */
  public long sizeHere() {
    return GameMover.size(folder);
  }

  /**
   * Moves the game to the other place, a card or the device itself, or has it come there when there is none yet. Says
   * what went wrong, or null. After it this object is of no use any more: make a new one.
   */
  public String moveToOtherPlace(Progress progress) {
    drop();
    try {
      File to = place.isOnCard() ? null : place.card();
      if (!place.isGone()) {
        GameMover.copy(folder, to == null ? GamePlace.inside(context) : to, progress);
      }
      place.keep(to);
      GameMover.clear(folder);
      return null;
    } catch (IOException | RuntimeException e) {
      return Words.say("Moving failed: %s", e.getMessage());
    }
  }

  // ---- taking it

  /**
   * Copies what was chosen, and makes all that the app makes of it; says what went wrong, or null. Also for after an
   * update, when nothing was chosen.
   */
  public String take(Progress progress) {
    try {
      String problem = new FileCopier(this, context.getFilesDir(), progress).run();
      drop();
      if (problem != null) {
        return problem;
      }
      if (foundIpa != null) {
        markSeen(foundIpa);
        foundIpa = null;
      }
      String missing = missing();
      return missing == null ? null : PcVersion.isCutOff(missing);
    } catch (IOException | RuntimeException e) {
      return Words.say("Copying failed: %s", e.getMessage());
    }
  }
}
