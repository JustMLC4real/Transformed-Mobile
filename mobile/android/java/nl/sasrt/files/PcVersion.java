package nl.sasrt.files;

import android.content.Context;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import nl.sasrt.common.Words;
import nl.sasrt.game.Image;
import nl.sasrt.sound.Sounds;

/** Which files the port needs of the PC version, and how to find them in what the player chose. */
public final class PcVersion {
  /** It also has the sound's code books. */
  public static final String PROGRAM = "ASN_App_PcDx9_Final.exe";
  static final String FRONTEND = "Data/Frontend";
  static final String FRONTEND_LIST = "Data/Frontend.toc";
  static final String FRONTEND_PART = "Data/Frontend.M00";
  static final String DATA = "Data/GameData";
  static final String ASSETS = "Data/GameAssets";
  static final String[] PACKS = {FRONTEND, ASSETS, DATA};
  /** In the pack DATA of the version that the program is of: without it the game stops while it loads. */
  private static final String RACERS = "gamedata/racers.zat";
  /** In the pack ASSETS. The game picks its opponents out of them, and one without files made it stop during the race. */
  private static final String[] CHARACTERS = {"aiai", "alexkidd", "amigo", "amy", "bdjoe", "beat", "danicapatrick",
      "dragon", "eggman", "footballmanager", "gilius", "gum", "joemusashi", "knuckles", "meemee", "metalsonic", "nights",
      "pudding", "reala", "segabot", "shadow", "shogun", "sonic", "summer", "tails", "teamfortress", "ulala", "vyse",
      "winter", "wreckitralph", "yogscast"};

  static final String[] NEEDED = {FRONTEND_PART, FRONTEND_LIST, "Data/GameAssets.M00", "Data/GameAssets.M01",
      "Data/GameAssets.toc", "Data/GameData.M00", "Data/GameData.toc", Sounds.BANKS, "Data/sound/StreamsEng.pck",
      Sounds.STREAMS, PROGRAM};

  private static final int LARGEST_PROGRAM = 1 << 26;
  private static final String IS_FRONTEND_LIST = "(?i)(.*/)?Frontend\\.toc";
  private static final String IS_WANTED =
      "(?i)Data/\\w+\\.(M\\d\\d|toc)|Data/sound/(SoundBanks|Streams\\w+)\\.pck|Data/movies/\\w+\\.usm";

  /** Its files by the names they get here (such as Data/Frontend.toc), or null when it isn't among these. */
  static Map<String, SuppliedFile> find(List<SuppliedFile> files) {
    String dataFolder = dataFolder(files);
    if (dataFolder == null) {
      return null;
    }
    String programPath = dataFolder.replaceFirst("[^/]*/$", "") + PROGRAM;
    Map<String, SuppliedFile> found = new LinkedHashMap<>();
    for (SuppliedFile file : files) {
      if (file.path.equalsIgnoreCase(programPath)) {
        found.putIfAbsent(PROGRAM, file);
      } else if (file.path.startsWith(dataFolder)) {
        String name = "Data/" + file.path.substring(dataFolder.length());
        if (name.matches(IS_WANTED)) {
          found.putIfAbsent(asUsual(name), file);
        }
      }
    }
    return found;
  }

  /** The folder with Frontend.toc; when there are more, the one with the shortest path. */
  private static String dataFolder(List<SuppliedFile> files) {
    String shortest = null;
    for (SuppliedFile file : files) {
      if (file.path.matches(IS_FRONTEND_LIST)) {
        String folder = file.path.substring(0, file.path.length() - "Frontend.toc".length());
        if (shortest == null || folder.length() < shortest.length()) {
          shortest = folder;
        }
      }
    }
    return shortest;
  }

  /** The name with its capitals where they usually are: here, unlike on Windows, they matter. */
  private static String asUsual(String name) {
    String usual = name;
    for (String needed : NEEDED) {
      if (needed.equalsIgnoreCase(name)) {
        usual = needed;
      }
    }
    return usual.replaceFirst("(?i)^Data/sound/", "Data/sound/").replaceFirst("(?i)^Data/movies/", "Data/movies/");
  }

  /**
   * What is wrong with the files that were found, for the player to read; or null. What is in the folder already may be
   * missing (Packs.lacking).
   */
  static String problem(Context context, Map<String, SuppliedFile> files, File folder) throws IOException {
    for (String name : NEEDED) {
      boolean isCopied = !files.containsKey(name) && new File(folder, name).isFile();
      if (!isCopied && (!files.containsKey(name) || files.get(name).size == 0)) {
        return isCutOff(name);
      }
    }
    SuppliedFile program = files.get(PROGRAM);
    if (program != null && program.isInOrder()) {
      return null; // (to look into an archive's files all of it has to be unpacked: FileCopier sees to that)
    }
    if (program != null) {
      byte[] data = program.readAll(LARGEST_PROGRAM);
      if (!Image.fits(context, data)) {
        return isOther(PROGRAM);
      }
      Packs.takeKey(new ByteArrayInputStream(data));
    }
    if (!Packs.canReadLists()) {
      return isOther(PROGRAM);
    }
    for (String pack : PACKS) {
      String lacking = Packs.lacking(files, pack, folder);
      if (lacking != null) {
        return isCutOff(lacking);
      }
    }
    for (String pack : PACKS) {
      if (!isRightList(pack, Packs.readList(files, pack))) {
        return isOther(pack + Packs.LIST);
      }
    }
    return null;
  }

  /** Whether the list of a pack is of the version that the app needs, and not of an older or changed one. */
  static boolean isRightList(String pack, byte[] list) {
    if (pack.equals(DATA)) {
      return Packs.find(list, RACERS) != null;
    }
    for (String character : pack.equals(ASSETS) ? CHARACTERS : new String[0]) {
      if (Packs.find(list, "characters/" + character + "/" + character + ".cpu.spc") == null) {
        return false;
      }
    }
    return true;
  }

  static String isCutOff(String name) {
    return Words.say("This PC version is not complete: %s is missing or cut off.", name);
  }

  static String isOther(String name) {
    return Words.say(
        "%s is another one than the app needs. Let Steam verify the files of the game, and choose it again.", name);
  }
}
