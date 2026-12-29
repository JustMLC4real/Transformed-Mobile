package nl.sasrt;

import android.os.Bundle;
import java.util.List;
import nl.sasrt.chip.ChipTest;
import nl.sasrt.common.Words;
import nl.sasrt.files.GamePlace;
import nl.sasrt.files.RunLogs;
import nl.sasrt.menu.Question;
import nl.sasrt.settings.Options;

/**
 * What the device test does when a picture of its race is not right, though the chip test found nothing: it drives
 * there again with each of the other ways around faults of graphics drivers, until the pictures are right. After that
 * it measures as usual, without looking.
 */
final class PictureSearch {
  // Of host/app/device_test.cpp.
  private static final String ONLY_PICTURES = " SASRT_TESTPICTURES=only";
  private static final String JUDGED = "the picture of"; // (in the log)
  private static final String NO_PICTURES = " SASRT_TESTPICTURES=no";

  // In the launcher's saved state.
  private static final String LEVEL = "searchedLevel";
  private static final String TRIED = "searchedWay";
  private static final String HAS_FAILED = "searchedInVain";

  private static final int NONE = -1;

  private final LauncherActivity launcher;
  private final ChipTest chipTest;
  /** Where the picture was wrong; NONE: there is no search. */
  private int level = NONE;
  /** The way that is tried now. */
  private int way;
  private boolean hasFailed;
  private Question telling;

  PictureSearch(LauncherActivity launcher, ChipTest chipTest, Bundle state) {
    this.launcher = launcher;
    this.chipTest = chipTest;
    if (state != null) {
      level = state.getInt(LEVEL, NONE);
      way = state.getInt(TRIED);
      hasFailed = state.getBoolean(HAS_FAILED);
    }
  }

  void save(Bundle state) {
    state.putInt(LEVEL, level);
    state.putInt(TRIED, way);
    state.putBoolean(HAS_FAILED, hasFailed);
  }

  /** Before a test that the player starts. */
  void forget() {
    level = NONE;
    hasFailed = false;
  }

  /** Whether the pictures of the test that has just ended are still not right. */
  boolean hasFailed() {
    return hasFailed;
  }

  /** After each run of the test. True: it goes on with another one. */
  boolean goesOn(Options options) {
    launcher.menu().close(telling);
    if (options.wasTestStopped()) {
      forget();
      return false;
    }
    if (level == NONE) {
      level = options.wrongPicture();
      way = 0;
      if (level == NONE) {
        return false;
      }
      note("the device test");
    } else if (options.werePicturesRight()) {
      String found = chipTest.otherWays().get(way);
      note(found);
      chipTest.add(found);
      measure(options);
      return true;
    } else {
      note(chipTest.otherWays().get(way));
      way++;
    }
    List<String> ways = chipTest.otherWays();
    if (way >= ways.size()) {
      hasFailed = true;
      measure(options);
      return true;
    }
    telling = launcher.menu().ask(Words.say("DEVICE TEST"),
        Words.say("The picture is not right on this device. The test now tries another way to draw it: %s of %s.",
            way + 1, ways.size()),
        new String[] {Words.say("OK")});
    launcher.startTest(options.testEnvironment(level) + ONLY_PICTURES + " " + ways.get(way));
    return true;
  }

  private void note(String what) {
    chipTest.note(what + ": " + new RunLogs(GamePlace.inside(launcher)).lastLine(JUDGED));
  }

  private void measure(Options options) {
    level = NONE;
    launcher.startTest(options.testEnvironment() + NO_PICTURES);
  }
}
