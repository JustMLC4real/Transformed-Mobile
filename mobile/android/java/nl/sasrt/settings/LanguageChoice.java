package nl.sasrt.settings;

import android.content.SharedPreferences;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import nl.sasrt.common.Words;

/**
 * The language of the start screen or that of the game: the phone's own until the player chooses another. Where that
 * isn't one of the languages there are, it is English.
 */
public final class LanguageChoice {
  static final String LAUNCHER_KEY = "launcherlanguage";
  private static final String GAME_KEY = "gamelanguage";
  /** In the order of the game's own setting. */
  private static final String[] GAME_LANGUAGES = {"en", "fr", "de", "it", "es"};

  private final SharedPreferences store;
  private final String key;
  private final List<String> codes;

  private LanguageChoice(SharedPreferences store, String key, String[] codes) {
    this.store = store;
    this.key = key;
    this.codes = Arrays.asList(codes);
  }

  static LanguageChoice ofLauncher(SharedPreferences store) {
    return new LanguageChoice(store, LAUNCHER_KEY, Words.CODES);
  }

  static LanguageChoice ofGame(SharedPreferences store) {
    return new LanguageChoice(store, GAME_KEY, GAME_LANGUAGES);
  }

  /** How many can be chosen: the phone's own comes first. */
  public int count() {
    return codes.size() + 1;
  }

  /** Which of those is chosen. */
  public int index() {
    return codes.indexOf(store.getString(key, "")) + 1;
  }

  /** One further or back; false at the end. */
  public boolean step(int by) {
    int index = index() + by;
    if (index < 0 || index >= count()) {
      return false;
    }
    store.edit().putString(key, index == 0 ? "" : codes.get(index - 1)).apply();
    return true;
  }

  private static String phoneCode() {
    return Locale.getDefault().getLanguage();
  }

  /** Whether the phone's language is one of those there are. */
  public boolean hasPhoneLanguage() {
    return codes.contains(phoneCode());
  }

  /** The number of the language that it comes to; the game's own number, when it is the game's. */
  public int language() {
    int index = index();
    return index > 0 ? index - 1 : Math.max(0, codes.indexOf(phoneCode()));
  }

  /** The name of the language that it comes to. */
  public String languageName() {
    return Words.name(Words.of(codes.get(language())));
  }

  public String label() {
    if (index() > 0) {
      return languageName();
    }
    return Words.say(hasPhoneLanguage() ? "Device (%s)" : "Automatic (%s)", languageName());
  }
}
