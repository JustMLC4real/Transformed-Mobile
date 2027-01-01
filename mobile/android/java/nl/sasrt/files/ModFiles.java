package nl.sasrt.files;

import android.content.Context;
import android.net.Uri;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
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
      "frontend", "gamedata", "gamemodes", "genericfx", "levels", "localcharacters", "movies", "sound", "ui", "weapons"));
  /** In these are only files of one kind (host/windows/mods.cpp). */
  private static final Pattern OF_THE_HOST = Pattern.compile("(movies/|sound/)(.*)");
  private static final Pattern MOVIE_OR_SOUND = Pattern.compile("movies/[^/]+\\.usm|sound/[^/]+\\.pck");
  /** Progress to play on with, in a mod's folder: the game starts from a copy of it (GameActivity). */
  public static final String SAVE = "save/" + SaveFile.NAME;
  /** How many race, when a mod says so (guest/src/Mods.cpp). */
  private static final String RACERS = "racers.txt";
  /** A character in a folder of its own, without the folder that this belongs in. */
  private static final Pattern CHARACTER = Pattern.compile("(?:.*/)?((\\w+)/\\2\\.[cg]pu\\.spc)");
  private static final String IN_MENU = "_fe/";
  /** Settings for ReShade: its own, and presets, of which it names the one that is used. */
  private static final Pattern PRESET = Pattern.compile("(?:.*/)?((?:reshade|[^/]*preset[^/]*)\\.ini)");
  private static final String PRESETS = "look/";
  private static final String USED_PRESET = "(?m)^PresetPath=.*?([^\\\\/\\r\\n]+)\\r?$";
  /** The preset whose look the game gives its picture (guest/src/scene/SlSceneLook.cpp). */
  private static final String LOOK = "look.ini";
  private static final Pattern FOR_WINDOWS = Pattern.compile("(?i).*\\.(exe|dll|asi|bat|ps1)");
  private static final long SPACE_TO_LEAVE = 200L << 20;

  private ModFiles() {}

  /** Whether a mod with these files does something here. */
  public static boolean canUse(List<String> paths) {
    for (String path : paths) {
      if (!placesOf(path).isEmpty()) {
        return true;
      }
    }
    return false;
  }

  /** Whether some of it changes Windows' program, or is one itself: that does nothing here. */
  public static boolean hasWindowsPart(List<String> paths) {
    for (String path : paths) {
      if (FOR_WINDOWS.matcher(path.trim()).matches()) {
        return true;
      }
    }
    return false;
  }

  /** Where a file of a mod goes, seen from the game's Data folder; nowhere when it is not one of the game's. */
  static List<String> placesOf(String path) {
    String name = path.trim().replace('\\', '/').toLowerCase(Locale.ROOT);
    List<String> parts = Arrays.asList(name.split("/"));
    if (parts.contains("..")) {
      return Collections.emptyList();
    }
    if (parts.get(parts.size() - 1).equals(SaveFile.NAME)) {
      return Collections.singletonList(SAVE);
    }
    for (int i = 0; i < parts.size() - 1; i++) {
      if (FOLDERS.contains(parts.get(i))) {
        String place = String.join("/", parts.subList(i, parts.size()));
        boolean isUnknown = OF_THE_HOST.matcher(place).matches() && !MOVIE_OR_SOUND.matcher(place).matches();
        return isUnknown ? Collections.emptyList() : Collections.singletonList(place);
      }
    }
    Matcher preset = PRESET.matcher(name);
    if (preset.matches()) {
      return Collections.singletonList(PRESETS + preset.group(1));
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

  /**
   * The folders of its versions, when some have the same files: the game can have only one then. Else empty. What is in
   * none of the packs' folders (versionOf: "") goes with each, unless it is one of those that are the same.
   */
  public static List<String> versions(List<String> paths) {
    Map<String, Set<String>> versionsOfPlace = new HashMap<>();
    Set<String> versions = new TreeSet<>();
    Set<String> same = new HashSet<>();
    for (String path : paths) {
      for (String place : placesOf(path)) {
        Set<String> found = versionsOfPlace.computeIfAbsent(place, key -> new HashSet<>());
        found.add(versionOf(path));
        versions.add(versionOf(path));
        if (found.size() > 1) {
          same.addAll(found);
        }
      }
    }
    if (!same.contains("")) {
      versions.remove("");
    }
    return same.isEmpty() ? new ArrayList<>() : new ArrayList<>(versions);
  }

  /** What a mod has that sets how many race. */
  public static void writeRacers(File folder, int racers) throws IOException {
    folder.mkdirs();
    SafeFiles.write(new File(folder, RACERS), String.valueOf(racers).getBytes(StandardCharsets.US_ASCII));
  }

  /**
   * Unpacks what the game can use of a mod to a folder; of one with several versions only this one, and of one with
   * several characters only this one ("" for all).
   */
  public static void unpack(
      Context context, File packed, String version, String character, File folder, Progress progress)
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
        boolean isChosen = !versions.contains(its) || its.equals(version);
        if (!places.isEmpty() && isChosen && places.get(0).contains("/" + character)) {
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
    File save = new File(folder, SAVE);
    if (save.exists() && !SaveFile.isGood(Files.readAllBytes(save.toPath()))) {
      throw new IOException(Words.say("the file is damaged"));
    }
    chooseLook(folder);
    SafeFiles.settle(folder);
  }

  /** Of the presets only the one that its maker had on. */
  private static void chooseLook(File folder) throws IOException {
    File presets = new File(folder, PRESETS);
    File[] all = presets.listFiles();
    if (all == null) {
      return;
    }
    File own = new File(presets, "reshade.ini");
    File used = all[0].equals(own) ? all[all.length - 1] : all[0];
    if (own.exists()) {
      Matcher named = Pattern.compile(USED_PRESET).matcher(
          new String(Files.readAllBytes(own.toPath()), StandardCharsets.UTF_8));
      if (named.find()) {
        File chosen = new File(presets, named.group(1).trim().toLowerCase(Locale.ROOT));
        used = chosen.exists() ? chosen : used;
      }
    }
    SafeFiles.write(new File(folder, LOOK), Files.readAllBytes(used.toPath()));
    SafeFiles.wipe(presets);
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
