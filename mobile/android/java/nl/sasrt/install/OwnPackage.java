package nl.sasrt.install;

import java.io.IOException;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.HashMap;
import java.util.Map;
import java.util.zip.DataFormatException;
import nl.sasrt.common.Bytes;

/**
 * Makes the app with the icon of the player's own iOS version out of the app as it is shared.
 *
 * <p>Android replaces an app only by one that the same maker signed. The maker's key can't be in the app, and neither
 * can the icon. But that icon is the same for all players with the same iOS version, and so is the app with it in. So
 * the maker makes that app too, and signs it (scripts/android/own_package.py). Only the signature comes with the shared app. A
 * device that has the icon makes the same app, to the last bit, and puts the signature in. It fits nothing else.
 *
 * <p>This runs both on the device and on the maker's computer, so there is nothing of Android in it.
 */
final class OwnPackage {
  /** The signatures in the shared app, one for each known icon, by the checksum of the icon's file. */
  private static final String SIGNATURES = "assets/signatures/";

  private static final String MANIFEST = "AndroidManifest.xml";
  /** The same with the player's icon in place of the plain one. */
  private static final String OWN_MANIFEST = "assets/own_manifest.bin";
  /** The small picture that scripts/android/build_apk.py puts in the place of the player's icon. */
  private static final String ICON = "/own_icon.png";

  /** The name of the signature for the app with this icon. */
  static String signatureFor(byte[] icon) throws GeneralSecurityException {
    return SIGNATURES + Bytes.hex(MessageDigest.getInstance("SHA-256").digest(icon));
  }

  /** The app with this icon, or null when the shared app has no signature for that. */
  static byte[] make(byte[] shared, byte[] icon) throws IOException, GeneralSecurityException {
    byte[] signature = ApkMaker.read(shared, signatureFor(icon));
    return signature == null ? null : make(shared, icon, signature);
  }

  /** The same with a signature that is given; an empty one when it still has to be signed. */
  static byte[] make(byte[] shared, byte[] icon, byte[] signature) throws IOException, GeneralSecurityException {
    Map<String, byte[]> replacements = new HashMap<>();
    replacements.put(MANIFEST, ApkMaker.read(shared, OWN_MANIFEST));
    try {
      replacements.put(nameOfIcon(shared), IconFile.readable(icon));
    } catch (DataFormatException e) {
      throw new IOException("icon", e);
    }
    // The app with the PC version's icon keeps the other signatures, as the player may choose an iOS version later: then
    // it makes the app with that icon out of itself, the same as the shared app would. So those come first.
    String left = IconFile.isBitmap(icon) ? signatureFor(icon) : SIGNATURES;
    return ApkMaker.make(shared, replacements, name -> name.startsWith(left), signature);
  }

  private static String nameOfIcon(byte[] shared) throws IOException {
    for (String name : ApkMaker.names(shared)) {
      if (name.endsWith(ICON)) {
        return name;
      }
    }
    throw new IOException(ICON);
  }
}
