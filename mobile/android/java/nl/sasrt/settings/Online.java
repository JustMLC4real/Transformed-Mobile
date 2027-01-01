package nl.sasrt.settings;

import android.content.Context;
import android.content.SharedPreferences;
import java.util.Locale;
import java.util.Random;
import nl.sasrt.common.Words;
import nl.sasrt.install.Updater;

/** Whether and how the player races together with others, and under which name. For the game: host/online/online_calls.h. */
public final class Online {
  /** What the game gets when it has to go to a friend's lobby at once. */
  public static final String IS_ON = "SASRT_ONLINE=";
  public static final int LONGEST_NAME = 15;
  public static final int CODE_LENGTH = 5;

  private static final String WAY_KEY = "online";
  private static final String NAME_KEY = "onlinename";
  /** What scripts/android/build_apk.py puts in the manifest: the server's name, or "". */
  private static final String SERVER = "nl.sasrt.server";

  private static final String[] WAYS = {"", "wifi", "internet"};
  private static final String[] LABELS = {"Off", "Wi-Fi", "Internet"};
  private static final int WIFI = 1;
  private static final int INTERNET = 2;

  private final SharedPreferences store;
  private final String server;

  Online(Context context, SharedPreferences store) {
    this.store = store;
    server = Updater.manifestText(context, SERVER);
  }

  private int way() {
    int way = store.getInt(WAY_KEY, INTERNET);
    return way == INTERNET && !hasServer() ? WIFI : way;
  }

  /** Without one this version of the app can't play over the internet. */
  public boolean hasServer() {
    return !server.isEmpty();
  }

  public boolean isOn() {
    return way() > 0;
  }

  public String label() {
    return Words.say(LABELS[way()]);
  }

  public boolean canStep(int by) {
    int wanted = way() + by;
    return wanted >= 0 && wanted < (hasServer() ? WAYS.length : INTERNET);
  }

  /** False at the end. */
  public boolean step(int by) {
    if (!canStep(by)) {
      return false;
    }
    store.edit().putInt(WAY_KEY, way() + by).apply();
    return true;
  }

  /** The player's own, or one that nobody else is likely to have. */
  public String name() {
    String name = store.getString(NAME_KEY, "");
    if (name.isEmpty()) {
      name = "Player" + (1000 + new Random().nextInt(9000));
      store.edit().putString(NAME_KEY, name).apply();
    }
    return name;
  }

  /** An empty one gives a new one of the app's own. */
  public void setName(String wanted) {
    String name = cleaned(wanted);
    store.edit().putString(NAME_KEY, name.substring(0, Math.min(name.length(), LONGEST_NAME)).trim()).apply();
  }

  /** Only what the game's letters have, and no two spaces after each other. */
  private static String cleaned(String name) {
    return name.replaceAll("[^A-Za-z0-9 ._-]", "").replaceAll(" +", " ").trim();
  }

  /** As the service makes them, or "" when there is none; also from a whole message of Invitation, which ends with it. */
  public static String code(String typed) {
    String all = typed.toUpperCase(Locale.ROOT).trim();
    String code = all.replaceAll("[^A-Z0-9]", "");
    if (code.length() != CODE_LENGTH) {
      code = all.substring(all.lastIndexOf(' ') + 1);
    }
    return code.matches("[A-Z0-9]{" + CODE_LENGTH + "}") ? code : "";
  }

  /** For the game; with a space at the end, as it goes before other settings. */
  String environment() {
    if (!isOn()) {
      return "";
    }
    String text = IS_ON + WAYS[way()] + " SASRT_ONLINE_NAME=" + inOptions(name())
        + " SASRT_ONLINE_INVITE=" + inOptions(Words.say("The code for your friend: %s", "#")) + " ";
    return way() == INTERNET ? text + "SASRT_ONLINE_SERVER=" + server + " " : text;
  }

  private static String inOptions(String text) {
    return text.replace(" ", "%20");
  }

  /** What is added to go to a friend's lobby at once. */
  public static String environmentFor(String code) {
    return " SASRT_ONLINE_CODE=" + code;
  }
}
