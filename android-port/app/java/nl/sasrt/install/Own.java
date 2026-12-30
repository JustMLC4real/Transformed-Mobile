package nl.sasrt.install;

import android.content.Context;
import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.security.GeneralSecurityException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import nl.sasrt.files.Art;
import nl.sasrt.files.GamePlace;
import nl.sasrt.files.PcVersion;

/**
 * The app with the icon of the player's own iOS version, or without one, of the PC version. Android lets no app change its
 * icon, so the app replaces
 * itself, as with an update, by the same one with that icon in it (OwnPackage). The files, the progress and the
 * settings stay. Of a new version it makes such an app too, before it installs that.
 */
public final class Own {
  private static final String ICON_NAME = "own"; // (in res/mipmap-anydpi-v26)

  /** Whether the app that runs has an icon of the player's. */
  public static boolean isRunning(Context context) {
    int icon = context.getApplicationInfo().icon;
    return icon != 0 && context.getResources().getResourceEntryName(icon).equals(ICON_NAME);
  }

  /**
   * Whether there is an icon of the player's here that this app knows, and doesn't have. (The app with an icon has no
   * signature for that one, nor for a lesser one.)
   */
  public static boolean isPossible(Context context) {
    for (byte[] icon : icons(context)) {
      if (knows(context, icon)) {
        return true;
      }
    }
    return false;
  }

  /** Those of the player's versions, the best one first. */
  private static List<byte[]> icons(Context context) {
    List<File> files = new ArrayList<>(Arrays.asList(new Art(context).icons()));
    files.add(new File(new GamePlace(context).folder(), PcVersion.PROGRAM));
    List<byte[]> icons = new ArrayList<>();
    for (File file : files) {
      try {
        byte[] icon = file.isFile() ? Files.readAllBytes(file.toPath()) : null;
        if (icon != null && ProgramIcon.isProgram(icon)) {
          icon = ProgramIcon.largest(icon);
        }
        if (icon != null) {
          icons.add(icon);
        }
      } catch (IOException e) {
        Log.w("sasrt", "icon", e);
      }
    }
    return icons;
  }

  /** Whether this app has the signature that goes with the icon. */
  public static boolean knows(Context context, byte[] icon) {
    try {
      String signature = OwnPackage.signatureFor(icon).substring("assets/".length());
      context.getAssets().open(signature).close();
      return true;
    } catch (IOException | GeneralSecurityException e) {
      return false; // (it is not there)
    }
  }

  /**
   * Makes it out of the app as it is shared. False when there is no icon that this shared app knows: of an iOS version
   * that its maker did not have.
   */
  static boolean make(Context context, File shared, File to) throws IOException, GeneralSecurityException {
    byte[] apk = Files.readAllBytes(shared.toPath());
    for (byte[] icon : icons(context)) {
      byte[] own = OwnPackage.make(apk, icon);
      if (own != null) {
        Files.write(to.toPath(), own);
        return true;
      }
    }
    Log.i("sasrt", "no icon that this version knows");
    return false;
  }
}
