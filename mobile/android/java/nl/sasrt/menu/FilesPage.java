package nl.sasrt.menu;

import android.graphics.Canvas;
import android.graphics.Color;
import nl.sasrt.files.GameFiles;

/** The game's files: where they come from, and whether they are there; and the player's progress as a file. */
final class FilesPage extends MenuPage {
  private static final float TOP = 122;
  private static final float BOTTOM = 456;
  /** The row with where the game goes, and what becomes of the player's copies. */
  private static final float CHOICE_TOP = 468;
  private static final float CHOICE_BOTTOM = 514;
  private static final float CHOICE_WIDE = 210; // of it: what it is now
  /** The buttons for the player's progress, beside each other at the top. */
  private static final float SAVE_WIDTH = 260;
  private static final float SAVE_GAP = 12;
  /** What there is to say about another iOS version when its buttons don't fit. */
  static final String NO_TOUCH =
      "This iOS version does not have the buttons that the app knows, so you get the Windows ones. Choose iOS version 2.0 for the iOS buttons.";

  /** And how to get them without one. */
  static final String NO_IOS = "These are the buttons of the Windows version. For the iOS ones, choose an iOS version at Files.";

  private final GameFiles files;

  FilesPage(MenuView menu) {
    super(menu);
    files = menu.files;
  }

  @Override
  void draw(Canvas canvas) {
    painter.drawHeading(canvas, say("FILES"), say("From your own copies of the game"),
        layout.right - 3 * (SAVE_WIDTH + SAVE_GAP));
    boolean hasPc = files.missing() == null;
    boolean hasIos = files.art.hasIos();
    boolean isLooking = status.looking != null;
    boolean isSomethingToCopy = files.canCopy();
    boolean canCopy = isSomethingToCopy && !isLooking;
    float middle = layout.width / 2;
    float half = Math.min(middle - layout.left, 560);
    drawVersion(canvas, middle - half, middle - 11, say("PC VERSION"),
        say("The folder of Sonic & All-Stars Racing Transformed from your PC, or a .zip, .7z or .rar of it. About 8 GB."),
        files.isPcChosen(), hasPc, true);
    drawVersion(canvas, middle + 11, middle + half, say("IOS VERSION"),
        say("Gives you the iOS touch buttons and pause menu, but the game works without. The .ipa, or a .zip, .7z or .rar with it."),
        files.isIosChosen(), hasIos, false);
    if (!isLooking) {
      drawChoices(canvas, middle, half, isSomethingToCopy);
    }
    painter.setTextColour(status.problem != null && !isLooking ? MenuPainter.GOLD : Color.WHITE);
    painter.wrap(canvas, message(isSomethingToCopy, hasPc), middle, canCopy ? 540 : 556, half * 2 - 20, 17, 26,
        Letters.ROUND_X);
    if (canCopy) {
      float top = status.problem == null ? 530 : 576;
      float bottom = status.problem == null ? 590 : 628;
      button(canvas, middle - 230, top, middle + 230, bottom, say("START COPYING"), true,
          say("Copies what the game needs and gets everything ready"), menu.host::copyFiles);
    }
    if (!isLooking) {
      drawSaveButtons(canvas);
    }
  }

  /** Only what there is to choose now: a place when there is a card, and the copies when there is something to copy. */
  private void drawChoices(Canvas canvas, float middle, float half, boolean isSomethingToCopy) {
    boolean hasPlace = files.hasOtherPlace();
    boolean isAlone = hasPlace != isSomethingToCopy;
    float wide = half - 11;
    float left = isAlone ? middle - wide / 2 : middle - half;
    if (hasPlace) {
      choice(canvas, left, CHOICE_TOP, left + wide, CHOICE_BOTTOM, say("GAME IS KEPT ON"),
          say(files.place.isOnCard() ? "SD card" : "This device"), CHOICE_WIDE,
          say("Where the game's files are. On a slow card a track takes longer to load."), menu.host::changePlace);
      left = middle + 11;
    }
    if (isSomethingToCopy) {
      choice(canvas, left, CHOICE_TOP, left + wide, CHOICE_BOTTOM, say("YOUR OWN COPY"),
          say(files.deletesCopies ? "Goes after copying" : "Stays"), CHOICE_WIDE,
          say("Without it the game takes only half the space. You need it again if you ever remove this app."),
          this::changeCopies);
    }
  }

  private void changeCopies() {
    if (files.deletesCopies) {
      files.deletesCopies = false;
      menu.invalidate();
      return;
    }
    menu.ask(say("DELETE YOUR COPY?"),
        say("What you chose is deleted while it is copied. If you ever remove this app, you need a copy of the game again."),
        new String[] {say("DELETE IT"), say("KEEP IT")}, () -> {
          files.deletesCopies = true;
          menu.invalidate();
        });
  }

  /** What there is to do, or what went wrong. */
  private String message(boolean isSomethingToCopy, boolean hasPc) {
    if (status.looking != null) {
      return status.looking;
    }
    if (status.problem != null) {
      return status.problem;
    }
    if (isSomethingToCopy) {
      return "";
    }
    if (files.place.isGone()) {
      return say("The SD card with the game is not in the device. Put it back, or choose your PC version again.");
    }
    if (!hasPc) {
      return say("Choose your PC version. The iOS version can also come later.");
    }
    if (files.art.lacksTouch()) {
      return say(NO_TOUCH);
    }
    if (files.hasSpeech(options.gameLanguage.language())) {
      return say("The game is ready. There is nothing to do.");
    }
    return say(
        "The game is ready. Only the speech (%s) is still missing: choose your PC version again. Only what is missing is copied.",
        options.gameLanguage.languageName());
  }

  /** One of the two versions, with whether it is there and the buttons to choose it. */
  private void drawVersion(
      Canvas canvas, float left, float right, String name, String about, boolean isChosen, boolean isThere, boolean isNeeded) {
    painter.drawPanel(canvas, left, TOP, right, BOTTOM, name);
    painter.setTextColour(Color.WHITE);
    painter.wrap(canvas, about, left + 26, 204, right - left - 52, 17, 28, Letters.FROM_X);
    boolean isGood = isChosen || isThere;
    if (isGood) {
      painter.drawTick(canvas, left + 38, 348, 13);
    }
    String state = isChosen ? say("Found") : isThere ? say("On the device") : say(isNeeded ? "Still needed" : "Optional");
    painter.drawText(canvas, state, left + (isGood ? 62 : 26), 354, 18, Letters.FROM_X,
        isGood ? MenuPainter.GREEN : isNeeded ? MenuPainter.GOLD : Color.WHITE);
    float middle = (left + right) / 2;
    boolean isLit = isNeeded && !isGood && status.looking == null;
    button(canvas, left + 20, 380, middle - 7, 436, say("CHOOSE FILE"), isLit, say("Choose a file on the device"),
        () -> chooseWith(menu.host::chooseFile));
    button(canvas, middle + 7, 380, right - 20, 436, say("CHOOSE FOLDER"), isLit, say("Choose a folder on the device"),
        () -> chooseWith(menu.host::chooseFolder));
  }

  /** Not while the app still looks at the last choice. */
  private void chooseWith(Runnable choose) {
    if (status.looking == null) {
      choose.run();
    }
  }

  /** The last items: the first thing on this page is choosing the files. */
  private void drawSaveButtons(Canvas canvas) {
    float high = LABEL;
    for (String label : new String[] {say("EXPORT SAVE"), say("LOAD SAVE"), say("DELETE SAVE")}) {
      high = Math.min(high, LABEL * (SAVE_WIDTH - BESIDE_LABEL) / painter.bold.width(label, LABEL));
    }
    saveButton(canvas, 2, say("EXPORT SAVE"), high,
        say("Puts your progress in a file, for another device or the PC version"), menu.host::exportSave);
    saveButton(canvas, 1, say("LOAD SAVE"), high,
        say("Takes your progress from such a file, also from the PC version"), menu.host::importSave);
    saveButton(canvas, 0, say("DELETE SAVE"), high, say("Deletes your progress, to start the game from the beginning"),
        menu.host::deleteSave);
  }

  /** The one with so many others at its right. */
  private void saveButton(Canvas canvas, int others, String label, float high, String help, Runnable action) {
    float right = layout.right - others * (SAVE_WIDTH + SAVE_GAP);
    button(canvas, right - SAVE_WIDTH, 46, right, 98, label, high, false, help, action);
  }
}
