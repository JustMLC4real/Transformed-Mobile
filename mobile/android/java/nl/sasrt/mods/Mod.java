package nl.sasrt.mods;

import android.text.Html;
import java.util.ArrayList;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** A mod as GameBanana's list has it. That is also how the app remembers the ones on the device (ModLibrary). */
public final class Mod {
  /** The end of a sentence that is more than a cry: "Hello!" says nothing. */
  private static final Pattern SENTENCE_END = Pattern.compile("(?<=.{14})(?<!\\b[A-Z])[.!?](?= )");

  static final String IN_SHORT = "inShort"; // (what the app itself adds to the record)

  public final int id;
  public final String name;
  public final String maker;
  public final int likes;
  public final int views;
  /** Where its pictures are, a small one of each first. */
  public final List<String> smallPictures = new ArrayList<>();
  public final List<String> pictures = new ArrayList<>();
  /** What it does, in a sentence; "" as long as that is not known. */
  public final String inShort;
  final JSONObject record;

  Mod(JSONObject record) throws JSONException {
    this.record = record;
    id = record.getInt("_idRow");
    name = record.getString("_sName").trim();
    inShort = record.optString(IN_SHORT);
    JSONObject by = record.optJSONObject("_aSubmitter");
    maker = by == null ? "" : by.optString("_sName");
    likes = record.optInt("_nLikeCount");
    views = record.optInt("_nViewCount");
    JSONObject media = record.optJSONObject("_aPreviewMedia");
    JSONArray images = media == null ? null : media.optJSONArray("_aImages");
    for (int i = 0; images != null && i < images.length(); i++) {
      JSONObject image = images.getJSONObject(i);
      String folder = image.getString("_sBaseUrl") + "/";
      String whole = image.getString("_sFile");
      smallPictures.add(folder + image.optString("_sFile530", image.optString("_sFile220", whole)));
      pictures.add(folder + whole);
    }
  }

  /** Its page, for in a browser. */
  public String page() {
    return "https://gamebanana.com/mods/" + id;
  }

  /** What only its own page has. */
  public static final class Details {
    public final String about;
    /** What there is to get of it: more than one when the player has to choose. Empty: nothing that the game can use. */
    public final List<Choice> choices;
    /** Some of it is a program for Windows, or changes the one of the PC version: that part does nothing here. */
    public final boolean isPartlyForWindows;

    Details(JSONObject page, List<Choice> choices, boolean isPartlyForWindows) {
      this.isPartlyForWindows = isPartlyForWindows;
      about = plain(page.optString("_sText"));
      this.choices = choices;
    }
  }

  /** A file of it, or one of the versions in a file. */
  public static final class Choice {
    public final String name;
    public final long size;
    final String url;
    final String md5;
    final String version;
    /** The one character of it that is chosen; "" for all that is in it. */
    final String character;
    /** How many race with it; 0 for all other mods. Nothing has to be fetched for this. */
    public final int racers;

    Choice(JSONObject file, String name, String version) {
      this(file, name, version, "", 0);
    }

    Choice(JSONObject file, String name, String version, String character, int racers) {
      this.character = character;
      this.racers = racers;
      this.name = name;
      this.version = version;
      size = file.optLong("_nFilesize");
      url = file.optString("_sDownloadUrl");
      md5 = file.optString("_sMd5Checksum");
    }
  }

  /** What a maker wrote, without the signs of a page. */
  private static String plain(String page) {
    String text = Html.fromHtml(page, Html.FROM_HTML_MODE_COMPACT).toString();
    return text.replaceAll("[\\u00a0\\ufffc]", " ").replaceAll("\\n{3,}", "\n\n").trim();
  }

  /** The first sentence of that, which mostly says what the mod does. */
  static String inShort(String page) {
    String text = plain(page).replaceAll("\\s+", " ");
    Matcher end = SENTENCE_END.matcher(text);
    return end.find() ? text.substring(0, end.start() + 1) : text;
  }
}
