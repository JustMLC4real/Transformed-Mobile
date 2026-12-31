package nl.sasrt.files;

import android.content.Context;
import android.net.Uri;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.TreeSet;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.common.Words;

/**
 * What of a mod the game can use: files with the names of those in the game's packs. Makers of mods pack them each in
 * their own way, in a folder more or less, so their places are found by the folders that the packs have.
 */
public final class ModFiles {
  public interface Progress {
    void at(long bytes, long of);
  }

  /** The folders that the PC version's packs have. */
  private static final Set<String> FOLDERS = new HashSet<>(Arrays.asList("characters", "config", "fecharacters",
      "frontend", "gamedata", "gamemodes", "genericfx", "levels", "localcharacters", "ui", "weapons"));
  /** A character in a folder of its own, without the folder that this belongs in. */
  private static final Pattern CHARACTER = Pattern.compile("(?:.*/)?((\\w+)/\\2\\.[cg]pu\\.spc)");
  private static final String IN_MENU = "_fe/";
  private static final Pattern FOR_WINDOWS = Pattern.compile("(?i).*\\.(exe|dll|asi|bat|ps1)");
  private static final long SPACE_TO_LEAVE = 200L << 20;

  private ModFiles() {}

  /** Whether a mod with these files does something here: not one that changes Windows' program, or runs one itself. */
  public static boolean canUse(List<String> paths) {
    boolean hasFiles = false;
    for (String path : paths) {
      if (FOR_WINDOWS.matcher(path).matches()) {
        return false;
      }
      hasFiles |= !placesOf(path).isEmpty();
    }
    return hasFiles;
  }

  /** Where a file of a mod goes, seen from the game's Data folder; nowhere when it is not one of the game's. */
  static List<String> placesOf(String path) {
    String name = path.trim().replace('\\', '/').toLowerCase(Locale.ROOT);
    List<String> parts = Arrays.asList(name.split("/"));
    if (parts.contains("..")) {
      return Collections.emptyList();
    }
    for (int i = 0; i < parts.size() - 1; i++) {
      if (FOLDERS.contains(parts.get(i))) {
        return Collections.singletonList(String.join("/", parts.subList(i, parts.size())));
      }
    }
    Matcher character = CHARACTER.matcher(name);
    if (!character.matches()) {
      return Collections.emptyList();
    }
    String file = character.group(1);
    return file.contains(IN_MENU) ? Collections.singletonList("fecharacters/" + file)
                                  : Arrays.asList("characters/" + file, "localcharacters/" + file);
  }

  /** The folder that such a file's place is seen from: a mod can have one for each of its versions. */
  private static String versionOf(String path) {
    String name = path.trim().replace('\\', '/');
    String[] parts = name.split("/");
    int start = 0;
    for (int i = 0; i < parts.length - 1; i++) {
      if (FOLDERS.contains(parts[i].toLowerCase(Locale.ROOT))) {
        return name.substring(0, start);
      }
      start += parts[i].length() + 1;
    }
    return "";
  }

  /** The folders with other versions of the same files, of which the game can have only one; empty when there are none. */
  public static List<String> versions(List<String> paths) {
    Map<String, Set<String>> versionsOfPlace = new HashMap<>();
    for (String path : paths) {
      for (String place : placesOf(path)) {
        versionsOfPlace.computeIfAbsent(place, key -> new HashSet<>()).add(versionOf(path));
      }
    }
    Set<String> versions = new TreeSet<>();
    for (Set<String> found : versionsOfPlace.values()) {
      if (found.size() > 1) {
        versions.addAll(found);
      }
    }
    return new ArrayList<>(versions);
  }

  /** Unpacks what the game can use of a mod to a folder; of one with several versions only this one. */
  public static void unpack(Context context, File packed, String version, File folder, Progress progress)
      throws IOException {
    try (Supply supply = Supply.ofFile(context, Uri.fromFile(packed))) {
      List<SuppliedFile> wanted = new ArrayList<>();
      List<String> names = new ArrayList<>();
      long size = 0;
      for (SuppliedFile file : supply.files) {
        names.add(file.path);
      }
      List<String> versions = versions(names);
      for (SuppliedFile file : supply.files) {
        List<String> places = placesOf(file.path);
        String its = versionOf(file.path);
        if (!places.isEmpty() && (!versions.contains(its) || its.equals(version))) {
          wanted.add(file);
          size += file.size * places.size();
        }
      }
      if (wanted.isEmpty() || !canUse(names)) {
        throw new IOException(Words.say("there is nothing in it for the game"));
      }
      folder.mkdirs();
      if (folder.getUsableSpace() < size + SPACE_TO_LEAVE) {
        throw new IOException(Words.say("there is not enough free space on the device."));
      }
      long done = 0;
      for (SuppliedFile file : wanted) {
        done += unpack(file, folder);
        progress.at(done, size);
      }
    }
    SafeFiles.settle(folder);
  }

  /** How many bytes it wrote. */
  private static long unpack(SuppliedFile file, File folder) throws IOException {
    List<OutputStream> copies = new ArrayList<>();
    long size = 0;
    try (InputStream in = file.open()) {
      for (String place : placesOf(file.path)) {
        File copy = new File(folder, place);
        copy.getParentFile().mkdirs();
        copies.add(new FileOutputStream(copy));
      }
      byte[] block = new byte[1 << 18];
      int count;
      while ((count = in.read(block)) > 0) {
        for (OutputStream copy : copies) {
          copy.write(block, 0, count);
          size += count;
        }
      }
    } finally {
      for (OutputStream copy : copies) {
        copy.close();
      }
    }
    if (size != file.size * copies.size()) {
      throw new IOException(Words.say("the file is damaged"));
    }
    return size;
  }
}
