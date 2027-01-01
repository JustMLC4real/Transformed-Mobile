package nl.sasrt.mods;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.util.Log;
import java.io.EOFException;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.function.BooleanSupplier;
import nl.sasrt.common.Bytes;
import nl.sasrt.common.Web;
import nl.sasrt.common.Words;
import nl.sasrt.files.ModFiles;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** What GameBanana has for this game. Everything comes from there itself; nothing about the player or the phone is sent. */
final class ModShop {
  private static final String SITE = "https://gamebanana.com/";
  private static final String API = SITE + "apiv11/";
  private static final int GAME = 7138; // Sonic & All-Stars Racing Transformed
  private static final int ON_A_PAGE = 50;
  private static final int MOST_PAGES = 20;
  /** As many as a question has room for. */
  private static final int MOST_CHOICES = 6;
  private static final int LARGEST_PICTURE = 12 << 20;
  private static final long LARGEST_MOD = 2L << 30;
  /** A lost connection is waited for about a minute: so often, with so many milliseconds in between. */
  private static final int MOST_FAILURES = 15;
  private static final int PAUSE = 4000;
  /** Opens a character that costs money, without paying. */
  private static final int NOT_SHOWN = 484893;

  /** A program for Windows that changes one number in the game's files: how many race. The app does that itself. */
  private static final int RACER_COUNT = 53801;
  private static final int[] RACER_COUNTS = {2, 3, 4, 5, 6, 8}; // (without it there are 10)
  /** Its library for Windows gives the game Japanese files, which guest/src/Mods.cpp does here. */
  private static final int JAPANESE = 749191;
  /**
   * Has the two racers that only consoles had, in a folder called converted. The game's select screen has room for one
   * of them. (Some of its versions have others too, in folders that say little.)
   */
  private static final int CONSOLE_RACERS = 753794;
  private static final String BOTH_CONSOLE_RACERS = "converted";
  private static final String[][] CONSOLE_RACERS_APART = {{"Xbox Avatar", "avatar"}, {"Mii", "mii"}};
  private static final Map<String, String> CONSOLE_RACER_NAMES = new HashMap<>();

  static {
    CONSOLE_RACER_NAMES.put("beef boss", "Beef Boss (Mii)");
    CONSOLE_RACER_NAMES.put("build", "Mario (Gilius)");
  }

  private ModShop() {}

  static List<Mod> list() throws IOException, JSONException {
    List<JSONObject> shown = new ArrayList<>();
    for (int number = 1; number <= MOST_PAGES; number++) {
      JSONObject page = new JSONObject(Web.read(
          API + "Mod/Index?_nPerpage=" + ON_A_PAGE + "&_aFilters%5BGeneric_Game%5D=" + GAME + "&_nPage=" + number));
      JSONArray records = page.getJSONArray("_aRecords");
      List<JSONObject> here = new ArrayList<>();
      for (int i = 0; i < records.length(); i++) {
        JSONObject record = records.getJSONObject(i);
        boolean isForAll = !record.optBoolean("_bHasContentRatings");
        if (isForAll && record.optBoolean("_bHasFiles", true) && record.getInt("_idRow") != NOT_SHOWN) {
          here.add(record);
        }
      }
      describe(here);
      shown.addAll(here);
      if (records.length() < ON_A_PAGE) {
        break;
      }
    }
    List<Mod> mods = new ArrayList<>();
    for (JSONObject record : shown) {
      mods.add(new Mod(record));
    }
    return mods;
  }

  /** Adds to each what it does: that is not in the list itself. */
  private static void describe(List<JSONObject> records) throws IOException, JSONException {
    Map<Integer, JSONObject> byNumber = new HashMap<>();
    StringBuilder numbers = new StringBuilder();
    for (JSONObject record : records) {
      byNumber.put(record.getInt("_idRow"), record);
      numbers.append(numbers.length() == 0 ? "" : ",").append(record.getInt("_idRow"));
    }
    if (records.isEmpty()) {
      return;
    }
    JSONArray texts =
        new JSONArray(Web.read(API + "Mod/Multi?_csvRowIds=" + numbers + "&_csvProperties=_idRow,_sText"));
    for (int i = 0; i < texts.length(); i++) {
      JSONObject record = byNumber.get(texts.getJSONObject(i).optInt("_idRow"));
      if (record != null) {
        record.put(Mod.IN_SHORT, Mod.inShort(texts.getJSONObject(i).optString("_sText")));
      }
    }
  }

  static Mod.Details details(Mod mod) throws IOException, JSONException {
    JSONObject page = new JSONObject(Web.read(API + "Mod/" + mod.id + "/ProfilePage"));
    JSONArray files = page.optJSONArray("_aFiles");
    List<Mod.Choice> choices = new ArrayList<>();
    boolean isPartlyForWindows = false;
    for (int i = 0; files != null && i < files.length() && choices.size() < MOST_CHOICES; i++) {
      if (mod.id == RACER_COUNT) {
        for (int racers : RACER_COUNTS) {
          choices.add(new Mod.Choice(files.getJSONObject(i), Words.say("%s racers", racers), "", "", racers));
        }
        break;
      }
      isPartlyForWindows |= addChoices(mod, files.getJSONObject(i), choices);
    }
    return new Mod.Details(page, choices, isPartlyForWindows && mod.id != JAPANESE);
  }

  /** Whether a file that has something for the game has something for Windows too. */
  private static boolean addChoices(Mod mod, JSONObject file, List<Mod.Choice> choices)
      throws IOException, JSONException {
    boolean isClean = !"infected".equals(file.optString("_sAvResult"));
    boolean isTheirs = file.optString("_sDownloadUrl").startsWith(SITE) && file.optLong("_nFilesize") < LARGEST_MOD;
    if (!isClean || !isTheirs) {
      return false;
    }
    List<String> inside = Arrays.asList(Web.read(API + "File/" + file.getInt("_idRow") + "/RawFileList").split("\n"));
    if (!ModFiles.canUse(inside)) {
      return false;
    }
    List<String> versions = ModFiles.versions(inside);
    String fileName = file.optString("_sFile").replaceFirst("\\.\\w+$", "");
    if (mod.id == CONSOLE_RACERS && versions.isEmpty()) {
      addConsoleRacers(file, "", choices);
    } else if (versions.isEmpty()) {
      String about = file.optString("_sDescription");
      choices.add(new Mod.Choice(file, about.isEmpty() ? fileName : about, ""));
    }
    for (String version : versions) {
      String name = version.isEmpty() ? fileName : nameOf(version);
      if (mod.id == CONSOLE_RACERS && name.equals(BOTH_CONSOLE_RACERS)) {
        addConsoleRacers(file, version, choices);
        continue;
      }
      String known = mod.id == CONSOLE_RACERS ? CONSOLE_RACER_NAMES.get(name) : null;
      choices.add(new Mod.Choice(file, known == null ? name : known, version));
    }
    return ModFiles.hasWindowsPart(inside);
  }

  private static void addConsoleRacers(JSONObject file, String version, List<Mod.Choice> choices) {
    for (String[] racer : CONSOLE_RACERS_APART) {
      choices.add(new Mod.Choice(file, racer[0], version, racer[1], 0));
    }
  }

  /** "Recolors/Red + White/Data/" is called "Red + White". */
  private static String nameOf(String version) {
    String folder = version.replaceFirst("(?i)(^|/)data/$", "/").replaceFirst("/$", "");
    return folder.substring(folder.lastIndexOf('/') + 1);
  }

  static Bitmap picture(String url) throws IOException {
    try (InputStream in = Web.connect(url).getInputStream()) {
      byte[] data = Bytes.read(in, LARGEST_PICTURE);
      Bitmap picture = BitmapFactory.decodeByteArray(data, 0, data.length);
      if (picture == null) {
        throw new IOException(url);
      }
      return picture;
    }
  }

  /** Fetches a mod's file; false when the player stopped it. An error when it is not what its page says. */
  static boolean fetch(Mod.Choice mod, File to, ModFiles.Progress progress, BooleanSupplier isStopped) throws IOException {
    MessageDigest sum;
    try {
      sum = MessageDigest.getInstance("MD5"); // (the only one that the site gives)
    } catch (NoSuchAlgorithmException e) {
      throw new IOException(e);
    }
    long done = 0;
    int failures = 0;
    try (OutputStream out = new FileOutputStream(to)) {
      while (done < mod.size) {
        long before = done;
        try {
          done = fetchFrom(mod, done, out, sum, progress, isStopped);
        } catch (Broken e) {
          done = e.done;
          failures = done > before ? 1 : failures + 1;
          if (failures == MOST_FAILURES || done == 0) {
            Log.w("sasrt", "mod", e);
            throw new IOException(
                Words.say("GameBanana cannot be reached. Is your device connected to the internet?"), e);
          }
          pause();
        }
        if (isStopped.getAsBoolean()) {
          return false;
        }
      }
    }
    if (done != mod.size || !Bytes.hex(sum.digest()).equalsIgnoreCase(mod.md5)) {
      throw new IOException(Words.say("the file is damaged"));
    }
    return true;
  }

  /** The connection was lost; what came is kept. */
  private static final class Broken extends IOException {
    final long done;

    Broken(IOException cause, long done) {
      super(cause.getMessage(), cause);
      this.done = done;
    }
  }

  /** Goes on where it was, until the end, the player or a lost connection stops it; gives how far it is then. */
  private static long fetchFrom(Mod.Choice mod, long start, OutputStream out, MessageDigest sum,
      ModFiles.Progress progress, BooleanSupplier isStopped) throws IOException {
    long done = start;
    byte[] block = new byte[1 << 16];
    HttpURLConnection connection = null;
    try {
      connection = Web.connect(mod.url, start);
      try (InputStream in = connection.getInputStream()) {
        while (done < mod.size && !isStopped.getAsBoolean()) {
          int count = in.read(block, 0, (int) Math.min(block.length, mod.size - done));
          if (count < 0) {
            throw new EOFException(mod.url);
          }
          out.write(block, 0, count);
          sum.update(block, 0, count);
          done += count;
          progress.at(done, mod.size);
        }
      }
      return done;
    } catch (IOException e) {
      throw new Broken(e, done);
    } finally {
      if (connection != null) {
        connection.disconnect();
      }
    }
  }

  private static void pause() throws IOException {
    try {
      Thread.sleep(PAUSE);
    } catch (InterruptedException e) {
      throw new IOException(e);
    }
  }
}
