package nl.sasrt;

import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.util.Log;
import java.io.IOException;
import java.util.Collections;
import java.util.List;
import nl.sasrt.common.Web;
import nl.sasrt.common.Words;
import nl.sasrt.files.GamePlace;
import nl.sasrt.files.RunLogs;
import nl.sasrt.install.Release;
import nl.sasrt.install.Updater;
import nl.sasrt.menu.Question;
import org.json.JSONException;

/**
 * Helps the player to report a problem on GitHub, but first says whether a newer version may solve it, and which problems
 * of devices like this one are known. Without internet it goes straight on to the form.
 */
final class ProblemReport {
  // What scripts/android/build_apk.py puts in the manifest: where the reports are, and the list of known problems.
  private static final String REPORTS = "nl.sasrt.reports";
  private static final String KNOWN = "nl.sasrt.known";

  private final LauncherActivity launcher;
  private final UpdateOffer updateOffer;

  ProblemReport(LauncherActivity launcher, UpdateOffer updateOffer) {
    this.launcher = launcher;
    this.updateOffer = updateOffer;
  }

  void begin() {
    Question looking = tellLooking();
    Updater.look(launcher.getApplicationContext(),
        found -> answer(looking, () -> offerUpdate(found)), none -> lookForKnown(looking));
  }

  private Question tellLooking() {
    return launcher.menu().ask(Words.say("REPORT A PROBLEM"), Words.say("Looking whether this problem is known..."),
        new String[] {Words.say("BACK")});
  }

  /** Not when the player went back meanwhile. */
  private void answer(Question looking, Runnable answer) {
    launcher.later.post(() -> {
      if (!launcher.isDestroyed() && launcher.menu().question() == looking) {
        answer.run();
      }
    });
  }

  private void offerUpdate(Release release) {
    launcher.setUpdate(release);
    launcher.menu().ask(Words.say("NEW VERSION %s", release.version),
        Words.say("Your problem may be solved in the new version. Try that one first."),
        new String[] {Words.say("UPDATE"), Words.say("REPORT ANYWAY"), Words.say("BACK")},
        () -> updateOffer.offer(release), () -> lookForKnown(tellLooking()));
  }

  private void lookForKnown(Question looking) {
    new Thread(() -> {
      String driver = new RunLogs(GamePlace.inside(launcher)).driver();
      List<KnownProblem> known = Collections.emptyList();
      try {
        known = KnownProblem.of(driver, Web.read(Updater.manifestText(launcher, KNOWN)));
      } catch (IOException | JSONException | RuntimeException e) {
        Log.i("sasrt", "known problems: " + e);
      }
      List<KnownProblem> found = known;
      answer(looking, () -> askAbout(found, 0, driver));
    }).start();
  }

  /** One after another; the form is for who has none of them. */
  private void askAbout(List<KnownProblem> known, int index, String driver) {
    if (index == known.size()) {
      open(form(driver));
      return;
    }
    KnownProblem problem = known.get(index);
    String text = Words.say("Other players with the same graphics chip have this:") + "\n\n" + problem.what + "\n\n"
        + Words.say("Is this your problem too? Then add your log to that report.");
    launcher.menu().ask(Words.say("KNOWN PROBLEM"), text,
        new String[] {Words.say("YES"), Words.say("NO"), Words.say("BACK")},
        () -> open(reports() + "/" + problem.issue), () -> askAbout(known, index + 1, driver));
  }

  private String reports() {
    return Updater.manifestText(launcher, REPORTS);
  }

  /** The player sees what is filled in, and sends it. The names are those of .github/ISSUE_TEMPLATE/bug_report.yml. */
  private String form(String driver) {
    Uri.Builder form = Uri.parse(reports() + "/new")
                           .buildUpon()
                           .appendQueryParameter("template", "bug_report.yml")
                           .appendQueryParameter("phone",
                               Build.MANUFACTURER + " " + Build.MODEL + ", Android " + Build.VERSION.RELEASE)
                           .appendQueryParameter("version", Updater.version(launcher));
    if (!driver.isEmpty()) {
      form.appendQueryParameter("title", shortName(driver) + ": ");
    }
    return form.build().toString();
  }

  /** "Adreno (TM) 740 (Qualcomm Technologies Inc. Adreno Vulkan Driver 0.676.1)" becomes "Adreno 740, driver 0.676.1". */
  static String shortName(String driver) {
    int about = driver.lastIndexOf(" (");
    if (about < 0 || !driver.endsWith(")")) {
      return driver;
    }
    String version = driver.substring(driver.lastIndexOf(' ') + 1, driver.length() - 1);
    return driver.substring(0, about).replace(" (TM)", "") + ", driver " + version;
  }

  private void open(String page) {
    Log.i("sasrt", "opens " + page);
    try {
      launcher.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(page)));
    } catch (ActivityNotFoundException e) {
      launcher.tell(Words.say("REPORT A PROBLEM"),
          Words.say("This device has no browser. Go to this page on another one: %s", reports()));
    }
  }
}
