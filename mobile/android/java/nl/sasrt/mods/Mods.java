package nl.sasrt.mods;

import android.content.Context;
import android.graphics.Bitmap;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.util.LruCache;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.function.Consumer;
import nl.sasrt.common.SafeFiles;
import nl.sasrt.common.Words;
import nl.sasrt.files.ModFiles;
import nl.sasrt.game.GameActivity;
import org.json.JSONException;

/**
 * The start screen's mods: what GameBanana has (ModShop), what is on the device (ModLibrary), and the one that is being
 * fetched. All of it is asked and changed from the screen's own thread; the slow work goes on behind it.
 */
public final class Mods {
  private static final int PICTURE_MEMORY = 48 << 20;

  private final Context context;
  private final File gameFolder;
  private final Runnable changed;
  private final Consumer<Mod> added;
  private final Handler screen = new Handler(Looper.getMainLooper());
  private final ExecutorService pages = Executors.newSingleThreadExecutor();
  private final ExecutorService pictureWork = Executors.newFixedThreadPool(2);
  private final LruCache<String, Bitmap> pictures = new LruCache<String, Bitmap>(PICTURE_MEMORY) {
    @Override
    protected int sizeOf(String url, Bitmap picture) {
      return picture.getByteCount();
    }
  };
  private final Set<String> asked = new HashSet<>(); // pictures that were asked for, or could not be had
  private final Map<Integer, Mod.Details> details = new HashMap<>();
  public final ModLibrary library;

  private List<Mod> found; // null: not looked yet
  private boolean isLooking;
  private String search = "";
  /** Shows only those on the device. */
  public boolean showsOwn;
  /** What went wrong, or null. */
  public String problem;

  private Mod fetching;
  private volatile float fetched;
  private volatile boolean isStopped;

  /** changed: there is something new to show; added: a mod came on the device, and is on. */
  public Mods(Context context, File gameFolder, Runnable changed, Consumer<Mod> added) {
    this.context = context;
    this.gameFolder = gameFolder;
    this.changed = changed;
    this.added = added;
    library = new ModLibrary(gameFolder);
  }

  /** Whether this is for the game in that folder. */
  public boolean isFor(File folder) {
    return folder.equals(gameFolder);
  }

  // ---- the list

  /** Has the list fetched, unless it is there, or could not be had: then the player says when to try again. */
  public void look() {
    if (found != null || isLooking || problem != null) {
      return;
    }
    isLooking = true;
    pages.execute(() -> {
      try {
        List<Mod> list = ModShop.list();
        screen.post(() -> found = list);
      } catch (IOException | JSONException | RuntimeException e) {
        Log.i("sasrt", "mods: " + e);
        screen.post(() -> problem = Words.say("GameBanana cannot be reached. Is your device connected to the internet?"));
      }
      screen.post(() -> {
        isLooking = false;
        changed.run();
      });
    });
  }

  public boolean isLooking() {
    return isLooking;
  }

  public String search() {
    return search;
  }

  public void setSearch(String text) {
    search = text.trim();
    changed.run();
  }

  /** What there is to show now. */
  public List<Mod> shown() {
    List<Mod> shown = new ArrayList<>();
    String wanted = search.toLowerCase(Locale.ROOT);
    for (Mod mod : showsOwn ? library.all() : found == null ? new ArrayList<Mod>() : found) {
      if ((mod.name + " " + mod.maker + " " + mod.inShort).toLowerCase(Locale.ROOT).contains(wanted)) {
        shown.add(mod);
      }
    }
    return shown;
  }

  // ---- one of them

  /** What its page says, or null as long as that is not here; it is asked for then. */
  public Mod.Details details(Mod mod) {
    if (!details.containsKey(mod.id)) {
      details.put(mod.id, null);
      problem = null;
      pages.execute(() -> {
        try {
          Mod.Details page = ModShop.details(mod);
          screen.post(() -> details.put(mod.id, page));
        } catch (IOException | JSONException | RuntimeException e) {
          Log.i("sasrt", "mod " + mod.id + ": " + e);
          screen.post(() -> problem = Words.say("GameBanana cannot be reached. Is your device connected to the internet?"));
        }
        screen.post(changed);
      });
    }
    return details.get(mod.id);
  }

  /** Has what could not be had asked for once more. */
  public void tryAgain() {
    details.values().removeIf(page -> page == null);
    asked.removeIf(url -> pictures.get(url) == null);
    problem = null;
  }

  /** Null as long as it is not here. */
  public Bitmap picture(String url) {
    Bitmap picture = pictures.get(url);
    if (picture == null && asked.add(url)) {
      pictureWork.execute(() -> {
        try {
          Bitmap here = ModShop.picture(url);
          here.setHasMipMap(true);
          screen.post(() -> {
            pictures.put(url, here);
            asked.remove(url); // (when it has to go for others, it can come again)
            changed.run();
          });
        } catch (IOException | RuntimeException e) {
          Log.i("sasrt", "picture " + url + ": " + e);
        }
      });
    }
    return picture;
  }

  // ---- fetching one

  /** The one that is being fetched, or null. */
  public Mod fetching() {
    return fetching;
  }

  /** How far that is, from 0 to 1. */
  public float fetched() {
    return fetched;
  }

  public void stop() {
    isStopped = true;
  }

  public void fetch(Mod mod, Mod.Choice chosen) {
    if (fetching != null) {
      return;
    }
    fetching = mod;
    fetched = 0;
    isStopped = false;
    problem = null;
    new Thread(() -> {
      File packed = new File(context.getCacheDir(), "mod");
      File unfinished = new File(library.folderOf(mod).getPath() + SafeFiles.UNFINISHED);
      String wrong = null;
      boolean isThere = false;
      try {
        if (context.getCacheDir().getUsableSpace() < chosen.size * 2) {
          throw new IOException(Words.say("there is not enough free space on the device."));
        }
        SafeFiles.wipe(unfinished);
        if (chosen.racers > 0) {
          ModFiles.writeRacers(unfinished, chosen.racers);
          SafeFiles.wipe(library.folderOf(mod));
          isThere = unfinished.renameTo(library.folderOf(mod));
        } else if (ModShop.fetch(chosen, packed, (bytes, of) -> show(.8f * bytes / of), () -> isStopped)) {
          ModFiles.unpack(context, packed, chosen.version, chosen.character, unfinished, (bytes, of) -> show(.8f + .2f * bytes / of));
          SafeFiles.wipe(library.folderOf(mod));
          isThere = unfinished.renameTo(library.folderOf(mod));
        }
      } catch (IOException | RuntimeException e) {
        Log.w("sasrt", "mod " + mod.id, e);
        wrong = Words.say("That did not work: %s", e.getMessage());
      }
      packed.delete();
      SafeFiles.wipe(unfinished);
      finish(mod, isThere, wrong);
    }).start();
  }

  /** Whether it is the progress of another player. */
  public boolean isSave(Mod mod) {
    return new File(library.folderOf(mod), ModFiles.SAVE).isFile();
  }

  public void delete(Mod mod) {
    library.delete(mod);
    SafeFiles.wipe(GameActivity.saveFolderOf(context, library.folderOf(mod)));
  }

  private void show(float part) {
    if (part - fetched >= .01f) {
      screen.post(() -> {
        fetched = part;
        changed.run();
      });
    }
  }

  private void finish(Mod mod, boolean isThere, String wrong) {
    screen.post(() -> {
      if (isThere) {
        library.add(mod);
      }
      fetching = null;
      problem = wrong;
      changed.run();
      if (isThere) {
        added.accept(mod);
      }
    });
  }
}
