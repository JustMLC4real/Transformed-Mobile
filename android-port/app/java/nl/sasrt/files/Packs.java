package nl.sasrt.files;

import java.io.File;
import java.io.IOException;
import java.util.Locale;
import java.util.Map;

/**
 * The packs that both versions of the game keep their files in: a list (.toc) and one or more parts (.M00, .M01, ...).
 */
final class Packs {
  static final String LIST = ".toc";
  private static final int LARGEST_LIST = 1 << 24;

  static String partName(String pack, int number) {
    return String.format(Locale.ROOT, "%s.M%02d", pack, number);
  }

  static byte[] readList(Map<String, SuppliedFile> files, String pack) throws IOException {
    return files.get(pack + LIST).readAll(LARGEST_LIST);
  }

  /**
   * The first part of a pack that is not there or is too short, by what its list says; or null. A part that was copied
   * before may be missing, as its original may have been deleted then; folder is where such copies are, or null.
   */
  static String lacking(Map<String, SuppliedFile> files, String pack, File folder) throws IOException {
    long[] sizes = Art.sizes(readList(files, pack));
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
