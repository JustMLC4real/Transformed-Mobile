package nl.sasrt.files;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.util.Locale;
import java.util.Map;
import java.util.zip.CRC32;
import nl.sasrt.common.Bytes;

/**
 * The packs that both versions of the game keep their files in: a list (.toc) and one or more parts (.M00, .M01, ...).
 * The lists are scrambled, with a key that the app takes out of the player's own PC version.
 */
final class Packs {
  static final String LIST = ".toc";
  private static final int LARGEST_LIST = 1 << 24;

  /** What the lists are scrambled with; null as long as the PC version's program wasn't there to read it from. */
  private static volatile byte[] key;

  /** Takes the key out of the PC version's program, unless that is another one than the app needs. */
  static void takeKey(InputStream program) throws IOException {
    long[] place = Art.keyPlaces();
    long left = place[0];
    while (left > 0) {
      long skipped = program.skip(left);
      if (skipped <= 0) {
        return;
      }
      left -= skipped;
    }
    byte[] found = Bytes.read(program, (int) place[1]);
    CRC32 sum = new CRC32();
    sum.update(found);
    if (sum.getValue() == place[2]) {
      key = found;
    }
  }

  static void takeKey(File program) throws IOException {
    try (InputStream in = new FileInputStream(program)) {
      takeKey(in);
    }
  }

  /** Whether both keys are in the PC version's program as they should be: without them the game wouldn't start. */
  static boolean areKeysIn(byte[] program) {
    long[] places = Art.keyPlaces();
    for (int i = 0; i < places.length; i += 3) {
      if (places[i] + places[i + 1] > program.length) {
        return false;
      }
      CRC32 sum = new CRC32();
      sum.update(program, (int) places[i], (int) places[i + 1]);
      if (sum.getValue() != places[i + 2]) {
        return false;
      }
    }
    return true;
  }

  /** Whether it can be told what is in a list; otherwise nothing is known to be wrong with one either. */
  static boolean canReadLists() {
    return key != null;
  }

  static long[] find(byte[] list, String name) {
    return key == null ? null : Art.find(list, key, name);
  }

  static long[] sizes(byte[] list) {
    return key == null ? null : Art.sizes(list, key);
  }

  static String partName(String pack, int number) {
    return String.format(Locale.ROOT, "%s.M%02d", pack, number);
  }

  /** One that isn't among the files was copied before: folder is where such copies are, or null. */
  static byte[] readList(Map<String, SuppliedFile> files, String pack, File folder) throws IOException {
    SuppliedFile list = files.get(pack + LIST);
    return list == null && folder != null
        ? Files.readAllBytes(new File(folder, pack + LIST).toPath())
        : list.readAll(LARGEST_LIST);
  }

  /**
   * The first part of a pack that is not there or is too short, by what its list says; or null. A part that was copied
   * before may be missing, as its original may have been deleted then; for folder see readList.
   */
  static String lacking(Map<String, SuppliedFile> files, String pack, File folder) throws IOException {
    long[] sizes = sizes(readList(files, pack, folder));
    if (sizes == null) {
      return pack + LIST;
    }
    for (int i = 0; i < sizes.length; i++) {
      String name = partName(pack, i);
      SuppliedFile part = files.get(name);
      boolean isCopied = part == null && folder != null && new File(folder, name).length() >= sizes[i];
      if (sizes[i] > 0 && !isCopied && (part == null || part.size < sizes[i])) {
        return name;
      }
    }
    return null;
  }
}
