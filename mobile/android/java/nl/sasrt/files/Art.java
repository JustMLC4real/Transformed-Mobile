package nl.sasrt.files;

import android.content.Context;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import nl.sasrt.common.SafeFiles;

/**
 * The look of the game's own menus and the iOS version's buttons and race screen, made on the phone out of the player's
 * own files (host/art; what it makes is checked by test/art_test.py). None of it comes with the app.
 *
 * <p>An empty file marks what has been made, such as menu_made.3, with the version of the way it was made.
 */
public final class Art {
  /**
   * Goes up when an update of the app makes them in another way: they are then made anew, out of the files that are on
   * the phone.
   */
  private static final int VERSION = 7;

  /** What is kept of the iOS version. */
  static final String[] IOS = {"ioshud_elements/ioshud_elements_en", "iostrack_intro/iostrack_intro_en",
      "iostrack_intro/iostrack_intro_fr", "iostrack_intro/iostrack_intro_ge", "iostrack_intro/iostrack_intro_it",
      "iostrack_intro/iostrack_intro_sp", "pausemenu/pausemenu_en", "pausemenu/pausemenu_fr", "pausemenu/pausemenu_ge",
      "pausemenu/pausemenu_it", "pausemenu/pausemenu_sp", "ioscommonprojects/ioscommonprojects_en",
      "ioscommonprojects/ioscommonprojects_fr", "ioscommonprojects/ioscommonprojects_ge",
      "ioscommonprojects/ioscommonprojects_it", "ioscommonprojects/ioscommonprojects_sp", "iosmainfe/iosmainfe_en"};

  private static final String MENU_MADE = "menu_made";
  private static final String TOUCH_MADE = "touch_made";
  /** A folder; the number goes up when they are made in another way. */
  private static final String TEST_BUTTONS = "testbuttons.1";
  private static final String IOS_BUTTONS = "touchbuttons_ios.1";
  private static final String WINDOWS_BUTTONS = "touchbuttons_windows.2";
  /** Another iOS version, whose files are not as this app expects them. */
  private static final String TOUCH_LACKS = "touch_lacks";
  private static final String[] TOUCH_FILES = {"touch_ios.tex", "hud_ios.bin", "intro_ios.bin", "pause_ios.bin"};
  /** With less than this left on the device, that may be why making something fails. */
  private static final long ENOUGH_SPACE = 100L << 20;

  static {
    System.loadLibrary("sasrt");
  }

  // These give what went wrong, or null.

  private static native String menu(String data, String out);

  private static native String touch(String data, String ios, String out);

  private static native String testButtons(String ios, String out);

  private static native String iosButtons(String ios, String out);

  private static native String windowsButtons(String data, String out);

  // These are for Packs, which has the key.

  /** Where a file is in a pack: the pack's number, the place in it and the size; null when it is not there. */
  static native long[] find(byte[] toc, byte[] key, String name);

  /** How large each part of a pack has to be, by its list; null when that is not one. */
  static native long[] sizes(byte[] toc, byte[] key);

  /** Of each key in the PC version's program its place, its size and its CRC-32: first that of the packs' lists. */
  static native long[] keyPlaces();

  /** Unpacks Deflate64 from one open file to another, and closes both. */
  static native void unpack64(int from, long place, long size, int to);

  private final File folder;

  public Art(Context context) {
    this(context.getFilesDir());
  }

  public Art(File folder) {
    this.folder = folder;
  }

  /** Where the start screen's pictures and letters are. */
  public File menu() {
    return new File(folder, "menu");
  }

  /** Where one of the IOS files is kept. */
  File ios(String name) {
    return new File(folder, "ios/" + name.substring(name.indexOf('/') + 1) + ".sip");
  }

  /** Where the icons of the iOS version are kept, the best one first: the picture for iTunes, and the app's own. */
  public File[] icons() {
    return new File[] {new File(folder, "ios/icon_itunes"), new File(folder, "ios/icon_app")};
  }

  public boolean hasMenu() {
    return mark(MENU_MADE, VERSION).isFile();
  }

  boolean hasTouch() {
    return mark(TOUCH_MADE, VERSION).isFile();
  }

  /** Whether the buttons and the race screen can't be made of the player's iOS version: then it is as on Windows. */
  public boolean lacksTouch() {
    return mark(TOUCH_LACKS, VERSION).isFile();
  }

  /** There is no iOS version, or not one that they can be made of. */
  public boolean isOnlyWindows() {
    return !hasIos() || lacksTouch();
  }

  /** Whether the iOS version was taken; an older one may not have all of the files. */
  public boolean hasIos() {
    return iosTaken().isFile();
  }

  /** Is there once all that is kept of the iOS version is. */
  File iosTaken() {
    return new File(folder, "ios/taken");
  }

  /** Makes the start screen's pictures and letters; needs only the PC version's Frontend pack and its program. */
  void makeMenu(File data) throws IOException {
    menu().mkdirs();
    failIf(menu(data.getPath(), menu().getPath()));
    SafeFiles.settle(menu());
    setMark(MENU_MADE);
  }

  /**
   * Makes the touch buttons, the race screen and the pause menu; needs also what is kept of the iOS version. When that
   * is one that can't be used for it, the game does without (lacksTouch).
   */
  void makeTouch(File data) throws IOException {
    File[] made = new File[TOUCH_FILES.length];
    for (int i = 0; i < made.length; i++) {
      made[i] = new File(folder, TOUCH_FILES[i]);
    }
    String problem = touch(data.getPath(), new File(folder, "ios").getPath(), folder.getPath());
    if (problem == null) {
      SafeFiles.settle(made);
      setMark(TOUCH_MADE);
      return;
    }
    if (folder.getUsableSpace() < ENOUGH_SPACE) {
      throw new IOException(problem);
    }
    Log.w("sasrt", "touch buttons: " + problem);
    for (File file : made) {
      file.delete();
    }
    setMark(TOUCH_LACKS);
  }

  /**
   * Where the round buttons for the device test are, which are made at the first test: takes a moment then. Null when
   * there is no iOS version to make them of.
   */
  public File testButtons() throws IOException {
    if (!new File(folder, TEST_BUTTONS).isDirectory() && (!hasIos() || lacksTouch())) {
      return null;
    }
    return madeOnce(TEST_BUTTONS, out -> testButtons(new File(folder, "ios").getPath(), out));
  }

  /** The same for the pictures of the touch buttons (ButtonPlaces.picture) of one of the two layouts. */
  public File touchButtons(boolean isWindows, File data) throws IOException {
    return isWindows ? madeOnce(WINDOWS_BUTTONS, out -> windowsButtons(data.getPath(), out))
                     : madeOnce(IOS_BUTTONS, out -> iosButtons(new File(folder, "ios").getPath(), out));
  }

  /** Makes pictures in a folder; gives what went wrong, or null. */
  private interface Maker {
    String make(String out);
  }

  /** Null when it can't be done. */
  private synchronized File madeOnce(String name, Maker maker) throws IOException {
    File made = new File(folder, name);
    if (made.isDirectory()) {
      return made;
    }
    File unfinished = new File(folder, name + ".new");
    unfinished.mkdirs();
    String problem = maker.make(unfinished.getPath());
    if (problem != null) {
      Log.w("sasrt", name + ": " + problem);
      return null;
    }
    SafeFiles.settle(unfinished);
    return unfinished.renameTo(made) ? made : unfinished;
  }

  void forgetTouch() {
    mark(TOUCH_MADE, VERSION).delete();
    mark(TOUCH_LACKS, VERSION).delete();
  }

  private static void failIf(String problem) throws IOException {
    if (problem != null) {
      throw new IOException(problem);
    }
  }

  private File mark(String what, int version) {
    return new File(folder, what + "." + version);
  }

  private void setMark(String what) throws IOException {
    for (int older = 1; older < VERSION; older++) {
      mark(what, older).delete();
    }
    Files.write(mark(what, VERSION).toPath(), new byte[0]);
  }
}
