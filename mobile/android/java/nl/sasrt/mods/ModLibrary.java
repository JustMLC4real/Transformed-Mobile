package nl.sasrt.mods;

import android.util.Log;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.files.ModFiles;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * The mods on the device: each in a folder of its own beside the game's (guest/src/Mods.cpp takes them from there), and
 * a list of them with which are on. The one that was turned on last is at the end: its files count when two have the same.
 */
public final class ModLibrary {
  private static final String FOLDER = "mods";
  private static final String LIST = "mods.json";
  private static final String CHOSEN = "SASRT_MODS=";

  private static final class Kept {
    final Mod mod;
    boolean isOn;

    Kept(Mod mod, boolean isOn) {
      this.mod = mod;
      this.isOn = isOn;
    }
  }

  private final File folder;
  private final List<Kept> mods = new ArrayList<>();

  ModLibrary(File gameFolder) {
    folder = new File(gameFolder, FOLDER);
    File list = new File(folder, LIST);
    if (!list.isFile()) {
      return;
    }
    try {
      JSONArray kept = new JSONArray(new String(Files.readAllBytes(list.toPath()), StandardCharsets.UTF_8));
      for (int i = 0; i < kept.length(); i++) {
        Mod mod = new Mod(kept.getJSONObject(i).getJSONObject("mod"));
        if (folderOf(mod).isDirectory()) {
          mods.add(new Kept(mod, kept.getJSONObject(i).getBoolean("on")));
        }
      }
    } catch (IOException | JSONException e) {
      Log.w("sasrt", "mods: " + e);
    }
  }

  private void save() {
    JSONArray kept = new JSONArray();
    try {
      for (Kept each : mods) {
        kept.put(new JSONObject().put("mod", each.mod.record).put("on", each.isOn));
      }
      SafeFiles.write(new File(folder, LIST), kept.toString().getBytes(StandardCharsets.UTF_8));
    } catch (IOException | JSONException e) {
      Log.w("sasrt", "mods: " + e);
    }
  }

  private Kept find(Mod mod) {
    for (Kept each : mods) {
      if (each.mod.id == mod.id) {
        return each;
      }
    }
    return null;
  }

  File folderOf(Mod mod) {
    return new File(folder, "gb" + mod.id);
  }

  /** The newest first. */
  List<Mod> all() {
    List<Mod> all = new ArrayList<>();
    for (Kept each : mods) {
      all.add(0, each.mod);
    }
    return all;
  }

  public boolean has(Mod mod) {
    return find(mod) != null;
  }

  public boolean isOn(Mod mod) {
    Kept kept = find(mod);
    return kept != null && kept.isOn;
  }

  /** Its files are in its folder now. */
  void add(Mod mod) {
    mods.remove(find(mod));
    mods.add(new Kept(mod, true));
    save();
  }

  public void turn(Mod mod, boolean on) {
    Kept kept = find(mod);
    kept.isOn = on;
    if (on) {
      mods.remove(kept);
      mods.add(kept);
    }
    save();
  }

  void delete(Mod mod) {
    mods.remove(find(mod));
    save();
    SafeFiles.wipe(folderOf(mod));
  }

  /** Another mod that is on and has some of the same files, or null. */
  public Mod rivalOf(Mod mod) {
    Set<String> own = filesIn(folderOf(mod), "", new HashSet<>());
    for (Kept each : mods) {
      if (each.isOn && each.mod.id != mod.id) {
        Set<String> files = filesIn(folderOf(each.mod), "", new HashSet<>());
        files.retainAll(own);
        if (!files.isEmpty()) {
          return each.mod;
        }
      }
    }
    return null;
  }

  private static Set<String> filesIn(File folder, String path, Set<String> found) {
    File[] inside = folder.listFiles();
    if (inside == null) {
      found.add(path);
      return found;
    }
    for (File each : inside) {
      filesIn(each, path + "/" + each.getName(), found);
    }
    return found;
  }

  /** For the game, to go after its other options: the folders of those that are on, in their order. */
  public String environment() {
    StringBuilder folders = new StringBuilder();
    for (Kept each : mods) {
      if (each.isOn) {
        folders.append(folders.length() == 0 ? " " + CHOSEN : "/").append(folderOf(each.mod).getName());
      }
    }
    return folders.toString();
  }

  /** The folder of the last mod in these options that is another player's progress, or null. */
  public static File saveIn(File gameFolder, String options) {
    File found = null;
    for (String option : options == null ? new String[0] : options.split("\\s+")) {
      if (option.startsWith(CHOSEN)) {
        for (String name : option.substring(CHOSEN.length()).split("/")) {
          File folder = new File(new File(gameFolder, FOLDER), name);
          found = new File(folder, ModFiles.SAVE).isFile() ? folder : found;
        }
      }
    }
    return found;
  }
}
