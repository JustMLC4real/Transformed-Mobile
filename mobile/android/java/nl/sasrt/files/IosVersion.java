package nl.sasrt.files;

import android.content.Context;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import nl.sasrt.common.Bytes;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.common.Words;
import nl.sasrt.install.Own;

/** The iOS version in what the player chose: only its pack "common" is used, and the app's icon. */
final class IosVersion {
  static final String PACK = "common";
  static final String LIST = PACK + Packs.LIST;
  /** What its icons are called here, in the order of Art.icons. */
  private static final String[] ICONS = {"icon for iTunes", "icon of the app"};

  private static final int LARGEST_ICON = 1 << 23;
  private static final int LARGEST_FILE = 1 << 26;
  private static final String IS_LIST = "(?i)(.*/)?data/pack/data/common\\.toc";
  /** The big picture for iTunes, and the pictures of the app itself. (scripts/android/own_package.py looks for the same.) */
  private static final String[] IS_ICON = {"(.*/)?iTunesArtwork(@2x)?", "(.*/)?[^/]+\\.app/AppIcon[^/]*\\.png"};

  /** Its files, by names such as common.toc; or null when it isn't among these. */
  static Map<String, SuppliedFile> find(List<SuppliedFile> files) {
    for (SuppliedFile list : files) {
      if (list.path.matches(IS_LIST)) {
        String packPath = list.path.substring(0, list.path.length() - "toc".length());
        Map<String, SuppliedFile> found = new LinkedHashMap<>();
        for (SuppliedFile file : files) {
          if (file.path.startsWith(packPath)) {
            found.put(PACK + "." + file.path.substring(packPath.length()), file);
          }
        }
        for (int i = 0; i < ICONS.length; i++) {
          SuppliedFile icon = findIcon(files, IS_ICON[i]);
          if (icon != null) {
            found.put(ICONS[i], icon);
          }
        }
        return found;
      }
    }
    return null;
  }

  /** The largest one that has such a name, or null. */
  private static SuppliedFile findIcon(List<SuppliedFile> files, String pattern) {
    SuppliedFile best = null;
    for (SuppliedFile file : files) {
      if (file.size < LARGEST_ICON && file.path.matches(pattern) && (best == null || file.size > best.size)) {
        best = file;
      }
    }
    return best;
  }

  private static String nameInPack(String name) {
    return "ui/felores/" + name + ".sta.sip";
  }

  /**
   * What is wrong with the files that were found, for the player to read; or null. Without the PC version it can't be told
   * yet: then keep looks again.
   */
  static String problem(Map<String, SuppliedFile> files) throws IOException {
    if (!Packs.canReadLists()) {
      return null;
    }
    String lacking = Packs.lacking(files, PACK, null);
    return lacking == null ? null : Words.say("This iOS version is not complete: %s is missing or cut off.", lacking);
  }

  /** Whether there is an icon that the app knows (Own); taken for so when it takes long to look. */
  static boolean isIconKnown(Context context, Map<String, SuppliedFile> files) throws IOException {
    for (String name : ICONS) {
      SuppliedFile icon = files.get(name);
      if (icon != null && (icon.isInOrder() || Own.knows(context, icon.readAll(LARGEST_ICON)))) {
        return true;
      }
    }
    return false;
  }

  /** Where one of the files to keep is in the pack. */
  private static final class Place {
    final String name;
    final int part;
    final long start;
    final long size;

    /** Found is what Packs.find gives. */
    Place(String name, long[] found) {
      this.name = name;
      part = (int) found[0];
      start = found[1];
      size = found[2];
    }
  }

  /**
   * Keeps the few files that the app uses, together some 30 MB, and the icons (Own). An older version may not have all
   * of them: see Art.lacksTouch.
   */
  static void keep(Map<String, SuppliedFile> files, Art art) throws IOException {
    art.iosTaken().delete();
    for (String name : Art.IOS) {
      art.ios(name).delete();
    }
    for (int i = 0; i < ICONS.length; i++) {
      File kept = art.icons()[i];
      SuppliedFile icon = files.get(ICONS[i]);
      if (icon == null) {
        kept.delete();
      } else {
        SafeFiles.write(kept, icon.readAll(LARGEST_ICON));
      }
    }
    InputStream in = null;
    int openPart = -1;
    long at = 0;
    try {
      for (Place place : placesInOrder(files)) {
        if (place.part != openPart) {
          if (in != null) {
            in.close();
          }
          in = files.get(Packs.partName(PACK, place.part)).open();
          openPart = place.part;
          at = 0;
        }
        skip(in, place.start - at);
        byte[] data = Bytes.read(in, (int) place.size);
        if (data.length != place.size) {
          throw damaged();
        }
        at = Math.max(at, place.start) + data.length;
        SafeFiles.write(art.ios(place.name), data);
      }
    } finally {
      if (in != null) {
        in.close();
      }
    }
    SafeFiles.write(art.iosTaken(), new byte[0]);
  }

  /** In the order in which they lie: a packed file can only be read from front to back. */
  private static List<Place> placesInOrder(Map<String, SuppliedFile> files) throws IOException {
    byte[] list = Packs.readList(files, PACK, null);
    if (Packs.sizes(list) == null) {
      throw damaged();
    }
    List<Place> places = new ArrayList<>();
    for (String name : Art.IOS) {
      long[] found = Packs.find(list, nameInPack(name));
      if (found != null && found[2] <= LARGEST_FILE) {
        places.add(new Place(name, found));
      }
    }
    places.sort(Comparator.<Place>comparingInt(place -> place.part).thenComparingLong(place -> place.start));
    return places;
  }

  private static void skip(InputStream in, long count) throws IOException {
    byte[] block = new byte[1 << 18];
    long left = count;
    while (left > 0) {
      int got = in.read(block, 0, (int) Math.min(block.length, left));
      if (got <= 0) {
        throw damaged();
      }
      left -= got;
    }
  }

  private static IOException damaged() {
    return new IOException(Words.say("the file is damaged"));
  }
}
