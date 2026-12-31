package nl.sasrt.install;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** A version of the app that can be fetched, as GitHub's page of releases tells of it. */
public final class Release {
  private static final String SHA256 = "sha256:";
  private static final String HEADING = "What is new";

  public final String version;
  private final String notes;
  /** Where the package is, or null when the release has none; its size, and its checksum when that is told. */
  String url;
  String sha256;
  long size;

  Release(JSONObject page) throws JSONException {
    version = page.getString("tag_name").replaceFirst("^[vV]", "");
    notes = page.optString("body", "");
    JSONArray files = page.getJSONArray("assets");
    for (int i = 0; i < files.length(); i++) {
      JSONObject file = files.getJSONObject(i);
      if (!file.getString("name").endsWith(".apk")) {
        continue;
      }
      url = file.getString("browser_download_url");
      size = file.getLong("size");
      String digest = file.optString("digest", "");
      if (digest.startsWith(SHA256)) {
        sha256 = digest.substring(SHA256.length());
      }
    }
  }

  /** Whether this version is newer than another, such as 1.10 than 1.9. */
  boolean isNewerThan(String other) {
    return isNewer(version, other);
  }

  static boolean isNewer(String version, String other) {
    String[] parts = version.replaceFirst("^[vV]", "").split("\\.");
    String[] otherParts = other.split("\\.");
    try {
      for (int i = 0; i < Math.max(parts.length, otherParts.length); i++) {
        int difference = numberAt(parts, i) - numberAt(otherParts, i);
        if (difference != 0) {
          return difference > 0;
        }
      }
    } catch (NumberFormatException e) {
      return false;
    }
    return false;
  }

  private static int numberAt(String[] parts, int index) {
    return index < parts.length ? Integer.parseInt(parts[index]) : 0;
  }

  /** What its text has under its heading "What is new", without the signs of its layout; without it, all of it. */
  public String whatIsNew() {
    StringBuilder all = new StringBuilder();
    StringBuilder news = new StringBuilder();
    boolean isNews = false;
    for (String line : notes.replace("\r", "").split("\n")) {
      if (line.startsWith("#")) {
        isNews = line.replaceAll("[#*:]", "").trim().equalsIgnoreCase(HEADING);
        continue;
      }
      String signsBecome = line.startsWith("* ") ? "-" : "";
      String text = line.replaceAll("[*`>]", signsBecome).trim();
      if (!text.isEmpty()) {
        all.append(text).append('\n');
        if (isNews) {
          news.append(text).append('\n');
        }
      }
    }
    return (news.length() > 0 ? news : all).toString().trim();
  }
}
