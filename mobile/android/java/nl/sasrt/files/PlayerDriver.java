package nl.sasrt.files;

import android.content.Context;
import android.net.Uri;
import android.os.Build;
import android.util.JsonReader;
import android.util.Log;
import java.io.BufferedInputStream;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import java.util.zip.ZipInputStream;
import nl.sasrt.common.Bytes;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.common.Words;

/**
 * A graphics driver that the player chose instead of the device's own, such as Turnip for a Snapdragon. It comes as the
 * .zip that other apps take too (libadrenotools: meta.json with the driver's libraries beside it), or as one .so. The
 * game loads it (android/native/player_driver.cpp); the start screen never does, as a driver can take an app down.
 */
public final class PlayerDriver {
  /** What the driver is called here, whatever its name was. The game's side knows it by this. */
  private static final String LIBRARY = "player_driver.so";
  private static final String HOOKS = "hooks";
  private static final String[] HOOK_LIBRARIES = {"libhook_impl.so", "libmain_hook.so"};
  private static final String NAME = "name.txt";
  private static final String META = "meta.json";

  /** What the loading relies on may change in a newer one. */
  private static final int NEWEST_ANDROID = 37;

  private static final int MOST_FILES = 64;
  private static final int LARGEST_META = 1 << 16;
  private static final long LARGEST = 256L << 20; // of all files together
  private static final int LONGEST_NAME = 60;

  // An ELF file's header: a library for a 64-bit ARM processor.
  private static final int ELF_HEADER = 20;
  private static final int IS_64_BITS = 2;
  private static final int IS_LIBRARY = 3;
  private static final int IS_ARM64 = 183;

  private final Context context;
  private final File folder;
  /** Is there while the player wants the driver; it stays here when not. */
  private final File isWanted;
  /** Is there from just before the game loads the driver until it has shown its first pictures. */
  private final File trying;

  public PlayerDriver(Context context) {
    this.context = context;
    folder = new File(context.getFilesDir(), "driver");
    isWanted = new File(folder, "wanted");
    trying = new File(folder.getPath() + "_trying");
  }

  public static boolean isPossible() {
    return Build.VERSION.SDK_INT <= NEWEST_ANDROID;
  }

  /** Whether the graphics chip is one for which there are such drivers: an Adreno, or a Mali. */
  public static boolean isKnownChip() {
    return isAdreno() || new File("/dev/mali0").exists();
  }

  public static boolean isAdreno() {
    return new File("/dev/kgsl-3d0").exists();
  }

  /** There is one, used or not. */
  public boolean isThere() {
    return new File(folder, LIBRARY).isFile();
  }

  public boolean isUsed() {
    return isPossible() && isThere() && isWanted.isFile();
  }

  public void use(boolean on) {
    try {
      if (on) {
        SafeFiles.write(isWanted, new byte[0]);
      } else {
        isWanted.delete();
      }
    } catch (IOException e) {
      Log.w("sasrt", "the player's driver: " + e);
    }
  }

  /** What its maker calls it. */
  public String name() {
    try {
      return new String(Files.readAllBytes(new File(folder, NAME).toPath()), StandardCharsets.UTF_8);
    } catch (IOException e) {
      return "";
    }
  }

  /** For the game, which is about to start; ends with a space when there is anything. */
  public String environment() {
    if (!isUsed()) {
      return "";
    }
    try {
      unpackHooks();
    } catch (IOException | RuntimeException e) {
      Log.w("sasrt", "the player's driver can't be loaded: " + e);
      return "";
    }
    return "SASRT_DRIVER=" + folder.getPath() + " ";
  }

  /**
   * Whether the last start with it came to nothing: the game stopped or hung before it showed enough pictures, or
   * Android could not load it. The device's own is used from then on.
   */
  public boolean hasFailed() {
    if (!trying.isFile()) {
      return false;
    }
    trying.delete();
    use(false);
    return true;
  }

  /** It was seen before a start that nothing of it comes on the screen: as if a start came to nothing. */
  public void reject() {
    try {
      SafeFiles.write(trying, new byte[0]);
    } catch (IOException e) {
      Log.w("sasrt", "the player's driver: " + e);
    }
  }

  // ---- taking a new one

  /** Unpacks what the player chose and uses it from now on. Says what is wrong with it, or null. */
  public String take(Uri chosen) {
    File unfinished = new File(folder.getPath() + SafeFiles.UNFINISHED);
    SafeFiles.wipe(unfinished);
    try {
      unfinished.mkdirs();
      String name = unpack(chosen, unfinished);
      if (name == null) {
        return Words.say("This is not a graphics driver for this device. Choose the .zip of one, as it was downloaded.");
      }
      SafeFiles.write(new File(unfinished, NAME), name.getBytes(StandardCharsets.UTF_8));
      SafeFiles.settle(unfinished);
      SafeFiles.wipe(folder);
      if (!unfinished.renameTo(folder)) {
        throw new IOException(folder.getName());
      }
      trying.delete();
      use(true);
      return null;
    } catch (IOException | RuntimeException e) {
      return Words.say("That did not work: %s", e.getMessage());
    } finally {
      SafeFiles.wipe(unfinished);
    }
  }

  /** Gives the driver's name, or null when it is not one. */
  private String unpack(Uri chosen, File to) throws IOException {
    try (InputStream opened = context.getContentResolver().openInputStream(chosen)) {
      if (opened == null) {
        throw new IOException(String.valueOf(chosen.getLastPathSegment()));
      }
      BufferedInputStream in = new BufferedInputStream(opened);
      in.mark(2);
      boolean isZip = in.read() == 'P' && in.read() == 'K';
      in.reset();
      if (isZip) {
        return unpackZip(in, to);
      }
      File library = new File(to, LIBRARY);
      copy(in, library, LARGEST);
      return isDriver(library) ? shortened(Supply.nameOf(context, chosen)) : null;
    }
  }

  private String unpackZip(InputStream from, File to) throws IOException {
    Meta meta = new Meta();
    int count = 0;
    long left = LARGEST;
    String onlyLibrary = null;
    ZipInputStream zip = new ZipInputStream(from);
    ZipEntry entry;
    while ((entry = zip.getNextEntry()) != null) {
      // only the last part of a name counts, so nothing can end up outside the folder
      String name = entry.getName().replaceFirst("^.*[/\\\\]", "");
      if (entry.isDirectory() || !name.matches("[\\w.+-]{1,128}")) {
        continue;
      }
      if (name.equals(META)) {
        meta.read(Bytes.read(zip, LARGEST_META));
      } else if (name.endsWith(".so")) {
        if (++count > MOST_FILES) {
          return null;
        }
        left -= copy(zip, new File(to, name), left);
        onlyLibrary = count == 1 ? name : null;
      }
    }
    String main = meta.library != null ? meta.library : onlyLibrary;
    if (main == null || !main.matches("[\\w.+-]+\\.so") || meta.leastAndroid > Build.VERSION.SDK_INT) {
      return null;
    }
    File library = new File(to, LIBRARY);
    boolean isGood = new File(to, main).renameTo(library) && isDriver(library);
    return isGood ? shortened(meta.name != null ? meta.name : main) : null;
  }

  /** What is used of a package's description. The rest is free text, and often not filled in. */
  private static final class Meta {
    String name;
    String library;
    int leastAndroid;

    void read(byte[] json) {
      try (JsonReader reader = new JsonReader(
               new InputStreamReader(new ByteArrayInputStream(json), StandardCharsets.UTF_8))) {
        reader.beginObject();
        while (reader.hasNext()) {
          switch (reader.nextName()) {
            case "name":
              name = reader.nextString();
              break;
            case "libraryName":
              library = reader.nextString();
              break;
            case "minApi":
              leastAndroid = reader.nextInt();
              break;
            default:
              reader.skipValue();
          }
        }
      } catch (IOException | IllegalStateException | NumberFormatException e) {
        Log.w("sasrt", META + ": " + e); // (it does without what comes after that)
      }
    }
  }

  /**
   * Gives how much it was; an error when it is more than allowed, whatever the zip says of it. Nothing can write to the
   * copy afterwards, as newer Androids want of what an app loads.
   */
  private static long copy(InputStream in, File to, long most) throws IOException {
    byte[] block = new byte[1 << 16];
    long size = 0;
    try (OutputStream out = new FileOutputStream(to)) {
      int count;
      while ((count = in.read(block)) > 0) {
        size += count;
        if (size > most) {
          throw new IOException(to.getName());
        }
        out.write(block, 0, count);
      }
    }
    to.setReadOnly();
    return size;
  }

  private static boolean isDriver(File library) throws IOException {
    byte[] header;
    try (InputStream in = new FileInputStream(library)) {
      header = Bytes.read(in, ELF_HEADER);
    }
    return header.length == ELF_HEADER && header[0] == 0x7f && header[1] == 'E' && header[2] == 'L' && header[3] == 'F'
        && header[4] == IS_64_BITS && header[16] == IS_LIBRARY && (header[18] & 0xff) == IS_ARM64;
  }

  private static String shortened(String name) {
    String line = name.replaceAll("\\s+", " ").trim();
    return line.length() <= LONGEST_NAME ? line : line.substring(0, LONGEST_NAME);
  }

  /**
   * What takes the place of Android's own functions while a driver is loaded has to lie in a folder, not in the apk. Each
   * time again, as it has to be of the same version as the app.
   */
  private void unpackHooks() throws IOException {
    File hooks = new File(folder, HOOKS);
    SafeFiles.wipe(hooks);
    hooks.mkdirs();
    try (ZipFile apk = new ZipFile(context.getApplicationInfo().sourceDir)) {
      for (String name : HOOK_LIBRARIES) {
        try (InputStream in = apk.getInputStream(apk.getEntry("lib/arm64-v8a/" + name))) {
          copy(in, new File(hooks, name), LARGEST);
        }
      }
    }
  }
}
