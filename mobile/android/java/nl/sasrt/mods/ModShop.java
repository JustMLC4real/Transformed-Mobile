package nl.sasrt.mods;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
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
  /** Opens a character that costs money, without paying. */
  private static final int NOT_SHOWN = 484893;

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
    for (int i = 0; files != null && i < files.length() && choices.size() < MOST_CHOICES; i++) {
      addChoices(files.getJSONObject(i), choices);
    }
    return new Mod.Details(page, choices);
  }

  private static void addChoices(JSONObject file, List<Mod.Choice> choices) throws IOException, JSONException {
    boolean isClean = !"infected".equals(file.optString("_sAvResult"));
    boolean isTheirs = file.optString("_sDownloadUrl").startsWith(SITE) && file.optLong("_nFilesize") < LARGEST_MOD;
    if (!isClean || !isTheirs) {
      return;
    }
    List<String> inside = Arrays.asList(Web.read(API + "File/" + file.getInt("_idRow") + "/RawFileList").split("\n"));
    if (!ModFiles.canUse(inside)) {
      return;
    }
    List<String> versions = ModFiles.versions(inside);
    if (versions.isEmpty()) {
      String about = file.optString("_sDescription");
      String name = file.optString("_sFile").replaceFirst("\\.\\w+$", "");
      choices.add(new Mod.Choice(file, about.isEmpty() ? name : about, ""));
    }
    for (String version : versions) {
      choices.add(new Mod.Choice(file, nameOf(version), version));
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
    HttpURLConnection connection = Web.connect(mod.url);
    long done = 0;
    try (InputStream in = connection.getInputStream(); OutputStream out = new FileOutputStream(to)) {
      byte[] block = new byte[1 << 16];
      int count;
      while (done <= mod.size && (count = in.read(block)) > 0) {
        if (isStopped.getAsBoolean()) {
          return false;
        }
        out.write(block, 0, count);
        sum.update(block, 0, count);
        done += count;
        progress.at(done, mod.size);
      }
    } finally {
      connection.disconnect();
    }
    if (done != mod.size || !Bytes.hex(sum.digest()).equalsIgnoreCase(mod.md5)) {
      throw new IOException(Words.say("the file is damaged"));
    }
    return true;
  }
}
