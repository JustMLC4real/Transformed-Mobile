package nl.sasrt.settings;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.Resources;
import android.telephony.TelephonyManager;
import java.util.Locale;
import nl.sasrt.common.Words;

/**
 * Where the player lives, which the PC version asks Windows: it gives AGES the Dreamcast's logo in another colour for each region.
 * The player can choose another region.
 */
public final class Region {
  private static final String KEY = "region";
  private static final String[] LABELS = {null, "PAL (blue)", "Japan/US (orange)"};
  /** A country in each, for the game's own table of countries (SumoPlatformSupport.cpp). */
  private static final String[] COUNTRIES = {null, "GB", "JP"};

  private final SharedPreferences store;
  private final String country;

  Region(Context context, SharedPreferences store) {
    this.store = store;
    country = countryOf(context);
  }

  /** That of the SIM card, as many have their device in the English of another country; else the device's. Or "". */
  private static String countryOf(Context context) {
    TelephonyManager phone = context.getSystemService(TelephonyManager.class);
    String sim = phone == null ? "" : phone.getSimCountryIso();
    String found = sim == null || sim.isEmpty() ? Resources.getSystem().getConfiguration().getLocales().get(0).getCountry() : sim;
    return found.matches("[A-Za-z]{2}") ? found.toUpperCase(Locale.ROOT) : "";
  }

  private int choice() {
    return Math.min(store.getInt(KEY, 0), LABELS.length - 1);
  }

  public String label() {
    return choice() > 0    ? Words.say(LABELS[choice()])
        : country.isEmpty() ? Words.say("Automatic")
                            : Words.say("Automatic (%s)", country);
  }

  public boolean canStep(int way) {
    int wanted = choice() + way;
    return wanted >= 0 && wanted < LABELS.length;
  }

  public boolean step(int way) {
    if (!canStep(way)) {
      return false;
    }
    store.edit().putInt(KEY, choice() + way).apply();
    return true;
  }

  /** For the game; with a space at the end, as it goes before other settings. */
  String environment() {
    String wanted = choice() > 0 ? COUNTRIES[choice()] : country;
    return wanted.isEmpty() ? "" : "SASRT_COUNTRY=" + wanted + " ";
  }
}
