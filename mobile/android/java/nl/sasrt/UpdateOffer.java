package nl.sasrt;

import android.os.SystemClock;
import nl.sasrt.common.Words;
import nl.sasrt.install.Release;
import nl.sasrt.install.Updater;
import nl.sasrt.menu.MenuView;
import nl.sasrt.menu.Question;

/** Says that there is a new version of the app, by itself or when the player asks, and gets it (Updater). */
final class UpdateOffer {
  /** The least time that "Looking..." is there, so that it isn't a flash. */
  private static final long LEAST_LOOKING = 700;
  private static final long BETWEEN_QUESTIONS = 500;
  private static final int LONGEST_NEWS = 260;
  /** After how many bytes it shows again how far it is. */
  private static final long STEP_SHOWN = 1 << 18;

  private final LauncherActivity launcher;
  private final InstallPermission permission;

  UpdateOffer(LauncherActivity launcher, InstallPermission permission) {
    this.launcher = launcher;
    this.permission = permission;
  }

  void look() {
    Question looking = launcher.menu().ask(
        Words.say("UPDATES"), Words.say("Looking for a new version..."), new String[] {Words.say("BACK")});
    long since = SystemClock.uptimeMillis();
    Updater.look(launcher.getApplicationContext(), found -> answer(looking, since, () -> {
      launcher.setUpdate(found);
      offer(found);
    }), why -> answer(looking, since, () -> tellNone(why)));
  }

  /** Not when the player went back meanwhile. */
  private void answer(Question looking, long since, Runnable answer) {
    launcher.later.postAtTime(() -> {
      if (!launcher.isDestroyed() && launcher.menu().question() == looking) {
        answer.run();
      }
    }, Math.max(SystemClock.uptimeMillis(), since + LEAST_LOOKING));
  }

  private void tellNone(String why) {
    String text = why.isEmpty() ? Words.say("You have the newest version: %s.", Updater.version(launcher)) : why;
    launcher.menu().ask(Words.say("UPDATES"), text, new String[] {Words.say("OK")});
  }

  /** When the app is opened: says it by itself, after what else is asked then. The star on the start screen stays. */
  void offerOnceFree(Release release) {
    if (launcher.isDestroyed()) {
      return;
    }
    if (launcher.menu().isAsking()) {
      launcher.later.postDelayed(() -> offerOnceFree(release), BETWEEN_QUESTIONS);
    } else if (launcher.isAtRest()) {
      offer(release);
    }
  }

  /** As many whole lines as there is room for; of a first line that is too long, whole words. */
  private static String shorten(String news) {
    if (news.length() <= LONGEST_NEWS) {
      return news;
    }
    int line = news.lastIndexOf('\n', LONGEST_NEWS);
    if (line > 0) {
      return news.substring(0, line) + "\n...";
    }
    return news.substring(0, Math.max(news.lastIndexOf(' ', LONGEST_NEWS), 0)) + "...";
  }

  void offer(Release release) {
    String news = shorten(release.whatIsNew());
    String text = news.isEmpty() ? "" : Words.say("What is new") + ":\n" + news + "\n\n";
    text +=
        Words.say("Your files, progress and settings stay. The app closes for the update. Open it again afterwards.");
    launcher.menu().ask(Words.say("NEW VERSION %s", release.version), text,
        new String[] {Words.say("UPDATE"), Words.say("LATER")},
        () -> permission.explainAndDo(Words.say("UPDATE"), () -> fetch(release)));
  }

  private void fetch(Release release) {
    MenuView menu = launcher.menu();
    menu.status.problem = null;
    menu.status.copied = 0;
    menu.status.isFetchingUpdate = true;
    menu.status.copying = Words.say("Version %s", release.version);
    menu.show(MenuView.Page.FILES);
    launcher.keepScreenOn(true);
    new Thread(()
                   -> Updater.fetch(launcher.getApplicationContext(), release, new FetchProgress(release.version),
                       problem -> launcher.later.post(() -> finish(problem))))
        .start();
  }

  private final class FetchProgress implements Updater.Progress {
    private final String version;
    private long shown;

    FetchProgress(String version) {
      this.version = version;
    }

    @Override
    public void at(long bytes, long of) {
      if (bytes - shown < STEP_SHOWN && bytes != of) {
        return;
      }
      shown = bytes;
      launcher.later.post(() -> {
        MenuView menu = launcher.menu();
        menu.status.copying = Words.say("%s   %s of %s MB", Words.say("Version %s", version), bytes >> 20, of >> 20);
        menu.status.copied = (float) bytes / of;
        menu.invalidate();
      });
    }
  }

  /** It is fetched and Android asks about it (null), or it is over: what went wrong, or "". */
  private void finish(String problem) {
    MenuView menu = launcher.menu();
    if (menu.status.copying != null) {
      launcher.keepScreenOn(false);
      menu.status.copying = null;
      menu.status.isFetchingUpdate = false;
      menu.slotMachine.leave();
      menu.rest();
      menu.show(MenuView.Page.HOME);
    }
    if (problem != null && !problem.isEmpty()) {
      menu.ask(Words.say("UPDATE"), problem, new String[] {Words.say("BACK")});
    }
  }
}
