package nl.sasrt.menu;

import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.RectF;
import java.util.Arrays;
import java.util.Locale;
import nl.sasrt.files.PlayerDriver;
import nl.sasrt.settings.DeviceTest;
import nl.sasrt.settings.FrameRates;
import nl.sasrt.settings.LanguageChoice;
import nl.sasrt.settings.LogoColour;
import nl.sasrt.settings.Online;
import nl.sasrt.settings.Options;
import nl.sasrt.settings.Setting;
import nl.sasrt.settings.SettingList;
import nl.sasrt.sound.Sound;

/**
 * The settings: on the left the levels, and the general settings that go for every level; on the right a list with the
 * settings of the chosen one. A pad goes into that list with a press, as left and right change a setting there, and
 * comes out by going back.
 */
final class SettingsPage extends MenuPage {
  private static final int LEVEL_COUNT = Options.LEVELS.length;
  /** The item after the levels. */
  private static final int GENERAL = LEVEL_COUNT;

  /** A row of the general settings. */
  private enum General {
    LAUNCHER_LANGUAGE,
    GAME_LANGUAGE,
    QUICK_START,
    UNLOCK_ALL,
    CREDITS,
    CONTROLS,
    TOUCH_BUTTONS,
    TOUCH_SHAKE,
    PAD_BUTTONS,
    GRAPHICS_DRIVER,
    RENDERER,
    READOUT,
    DREAMCAST_LOGO,
    HORNET_SHAKE,
    TOGETHER,
    PLAYER_NAME,
    FRIEND_CODE
  }

  /** What they are in: few enough in each to see all at once. */
  private static final General[][] PARTS = {
      {General.LAUNCHER_LANGUAGE, General.GAME_LANGUAGE, General.QUICK_START, General.UNLOCK_ALL, General.CREDITS},
      {General.CONTROLS, General.TOUCH_BUTTONS, General.TOUCH_SHAKE, General.PAD_BUTTONS},
      {General.GRAPHICS_DRIVER, General.RENDERER, General.READOUT, General.DREAMCAST_LOGO, General.HORNET_SHAKE},
      {General.TOGETHER, General.PLAYER_NAME, General.FRIEND_CODE}};
  private static final int GAME_PART = 0;
  private static final int CONTROLS_PART = 1;

  /** How many buttons are above the settings of a level. */
  private static final int RESETS = 2;

  private static final float TOP = 122;
  private static final float BOTTOM = 624;
  private static final float LEVEL_WIDTH = 342;
  private static final float LEVEL_HEIGHT = 80;
  private static final float LEVEL_STEP = 84.4f;
  private static final float ROW_HEIGHT = 48;
  private static final float ROW_STEP = 56;

  /** Goes one value back (-1) or further (1); false when there is none. */
  private interface Step {
    boolean by(int way);
  }

  /** What a row of the list shows. */
  private static final class Row {
    String name;
    String help;
    String label;
    boolean canGoLower;
    boolean canGoHigher;
    boolean isChanged;
    Step step;
    /** Instead of values: what a press opens. */
    Runnable open;
  }

  /** The list shows the general settings, not those of the chosen level. */
  private boolean showsGeneral;
  /** Which of PARTS. */
  private int part;
  /** What the glowing edge goes round; it is drawn last, as it goes over what is next to it. */
  private final RectF edged = new RectF();
  /** The row that is drawn, filled in anew for each. */
  private final Row row = new Row();

  SettingsPage(MenuView menu) {
    super(menu);
  }

  void showGeneral(boolean on) {
    showsGeneral = on;
  }

  /** Shows the part with this row; the number of the item that it is. */
  private int open(int wanted, General row) {
    part = wanted;
    return GENERAL + 1 + PARTS.length + Arrays.asList(PARTS[wanted]).indexOf(row);
  }

  int languageItem() {
    return open(GAME_PART, General.LAUNCHER_LANGUAGE);
  }

  /** The row that leads to a page. */
  int itemOf(MenuView.Page page) {
    return page == MenuView.Page.CREDITS
        ? open(GAME_PART, General.CREDITS)
        : open(CONTROLS_PART, page == MenuView.Page.PADS ? General.PAD_BUTTONS : General.TOUCH_BUTTONS);
  }

  @Override
  int mainItem() {
    return showsGeneral ? GENERAL : options.chosenLevel();
  }

  @Override
  void draw(Canvas canvas) {
    painter.drawHeading(canvas, say("SETTINGS"), say("Choose a level and change it"));
    DeviceTest test = options.test();
    int best = test == null ? -1 : options.frameRates.bestLevel(test);
    edged.setEmpty();
    for (int level = 0; level < LEVEL_COUNT; level++) {
      drawLevel(canvas, level, test, level == best);
    }
    drawGeneral(canvas);
    drawEdge(canvas);
    edged.setEmpty();
    drawPanel(canvas, test);
    // (last, as the levels are found by their number)
    button(canvas, layout.right - 250, 46, layout.right, 98, say("DEVICE TEST"), false,
        say("Let your device drive a short race to find the best level"), () -> menu.show(MenuView.Page.TEST));
  }

  private void drawEdge(Canvas canvas) {
    if (!edged.isEmpty()) {
      painter.drawEdge(canvas, edged);
    }
  }

  // ---- on the left

  /**
   * The button of a level or of the general settings. The glowing edge goes round the one whose list is open; the level
   * in use stays lit next to it.
   */
  private void drawChoice(Canvas canvas, int number, String help) {
    float top = TOP + number * LEVEL_STEP;
    MenuItem item = items.add(layout.left, top, layout.left + LEVEL_WIDTH, top + LEVEL_HEIGHT, help, () -> {
      showsGeneral = number == GENERAL;
      if (number < LEVEL_COUNT) {
        options.choose(number);
      }
      menu.scroll.position = 0;
      if (items.usesPad) { // the first setting: before it are the parts, or the two resets of a level
        items.focus = GENERAL + 1 + (showsGeneral ? PARTS.length : RESETS);
      }
      menu.invalidate();
    });
    item.sound = Sound.NAVIGATE;
    boolean isOpen = mainItem() == number;
    painter.drawButton(canvas, item.area, isOpen || number == options.chosenLevel(), items.isDown(item));
    if (items.usesPad ? items.isAimed(item) : isOpen) {
      edged.set(item.area);
    }
  }

  private void drawLevel(Canvas canvas, int level, DeviceTest test, boolean isBest) {
    drawChoice(canvas, level, aboutLevel(level));
    float left = layout.left;
    float top = TOP + level * LEVEL_STEP;
    painter.drawPicture(canvas, painter.pictures.medals[level], left + 58, top + LEVEL_HEIGHT / 2, 68, 255);
    if (level == options.chosenLevel()) {
      painter.drawTick(canvas, left + 84, top + LEVEL_HEIGHT - 19, 12);
    }
    String name = Options.levelName(level);
    float nameY = top + (test == null ? 45 : 38); // (below the gloss)
    float nameRoom = LEVEL_WIDTH - 186;
    painter.drawFitted(canvas, painter.bold, name, left + 116, nameY, 19, nameRoom, Letters.FROM_X, Color.WHITE);
    float x = left + 116 + Math.min(nameRoom, painter.bold.width(name, 19)) + 18;
    if (options.isChanged(level)) {
      painter.drawPicture(canvas, painter.pictures.star, x, nameY - 7, 21, 255);
      x += 27;
    }
    if (isBest) {
      painter.drawPicture(canvas, painter.pictures.ribbon, x + 2, nameY - 7, 26, 255);
    }
    drawLine(canvas, options.label(level, SettingList.RESOLUTION), nameY + (test == null ? 21 : 17),
        test == null ? 14 : 13);
    if (test != null) {
      FrameRates rates = options.frameRates;
      String expected = test.canHave(level)
          ? say("cool %s · hot %s", rates.at(test, level, false), rates.at(test, level, true))
          : say("TOO HEAVY?");
      drawLine(canvas, expected, nameY + 32, 13);
    }
  }

  private void drawGeneral(Canvas canvas) {
    drawChoice(canvas, GENERAL, say("Language, controls, graphics driver and playing together"));
    float x = layout.left + 58;
    float top = TOP + GENERAL * LEVEL_STEP;
    float middle = top + LEVEL_HEIGHT / 2;
    painter.parts.ball(canvas, x, middle, 29, mainItem() == GENERAL);
    painter.drawPicture(canvas, painter.pictures.gear, x, middle, 40, 255);
    painter.parts.ballShine(canvas, x, middle, 29);
    painter.drawFitted(canvas, painter.bold, say("GENERAL"), layout.left + 116, top + 38, 19, LEVEL_WIDTH - 130,
        Letters.FROM_X, Color.WHITE);
    drawLine(canvas, say("Language") + ": " + options.launcherLanguage.label(), top + 55, 13);
    drawLine(canvas, say("Touch controls") + ": " + options.controlsLabel(), top + 70, 13);
  }

  /** One of the smaller lines on such a button. */
  private void drawLine(Canvas canvas, String what, float y, float high) {
    painter.drawFitted(
        canvas, painter.din, what, layout.left + 117, y, high, LEVEL_WIDTH - 130, Letters.FROM_X, MenuPainter.SOFT);
  }

  // ---- on the right

  private void drawPanel(Canvas canvas, DeviceTest test) {
    int level = options.chosenLevel();
    boolean isChanged = !showsGeneral && options.isChanged(level);
    boolean isOptimized = !showsGeneral && test != null && options.isOptimized(test, level);
    float left = layout.left + LEVEL_WIDTH + 22;
    String title;
    if (showsGeneral) {
      title = say("GENERAL");
    } else if (isChanged) {
      title = say(isOptimized ? "%s  OPTIMIZED" : "%s  CHANGED", Options.levelName(level));
    } else {
      title = Options.levelName(level);
    }
    painter.drawPanel(canvas, left, TOP, layout.right, BOTTOM, title);
    if (showsGeneral) {
      drawParts(canvas, left);
    } else {
      drawResets(canvas, left, test, isChanged, isOptimized);
    }
    drawList(canvas, left);
  }

  private void drawParts(Canvas canvas, float panelLeft) {
    String[] names = {say("GAME"), say("CONTROLS"), say("GRAPHICS"), say("ONLINE")};
    String[] helps = {say("Languages, quick start and what is unlocked"), say("Touch buttons, controllers and vibration"),
        say("What draws the game, and how AGES looks"), say("Race together with others")};
    float space = 8;
    float left = panelLeft + 18;
    float width = (layout.right - 18 - left + space) / names.length;
    float high = 14.5f;
    for (String name : names) {
      high = Math.min(high, 14.5f * (width - space - 24) / painter.bold.width(name, 14.5f));
    }
    for (int i = 0; i < names.length; i++) {
      int number = i;
      boolean isOpen = part == i;
      MenuItem item = items.add(left + i * width, 180, left + (i + 1) * width - space, 230, helps[i], () -> {
        part = number;
        menu.scroll.position = 0;
        menu.invalidate();
      });
      item.sound = Sound.NAVIGATE;
      item.isInPanel = true;
      painter.drawButton(canvas, item.area, isOpen, items.isDown(item));
      if (items.usesPad ? items.isAimed(item) : isOpen) {
        painter.drawEdge(canvas, item.area);
      }
      painter.drawFitted(canvas, painter.bold, names[i], item.area.centerX(), 205 + high * .38f, high,
          width - space - 24, Letters.ROUND_X, Color.WHITE);
    }
  }

  /** Back to the level as it comes, or as it suits this phone; lit when that is how it stands. */
  private void drawResets(Canvas canvas, float panelLeft, DeviceTest test, boolean isChanged, boolean isOptimized) {
    int level = options.chosenLevel();
    float left = panelLeft + 18;
    float right = layout.right - 18;
    float width = (layout.right - panelLeft - 36 - 12) / 2;
    drawReset(canvas, left, left + width, say("RESET TO DEFAULT"), !isChanged,
        say("Puts everything in this level back to how it came"), () -> {
          options.restore(level);
          menu.invalidate();
        });
    String help = say(test == null
            ? "This needs the device test first"
            : "Resets this level, with a resolution that stays smooth on your device, even when it is hot");
    drawReset(canvas, right - width, right, say("RESET TO OPTIMIZED"), isOptimized, help, () -> {
      if (test == null) {
        menu.host.offerTest();
      } else {
        options.optimize(test, level);
      }
      menu.invalidate();
    });
  }

  private void drawReset(
      Canvas canvas, float left, float right, String label, boolean isSo, String help, Runnable action) {
    MenuItem item = items.add(left, 180, right, 230, help, action);
    item.isInPanel = true;
    painter.drawButton(canvas, item.area, isSo, items.isDown(item));
    if (items.isAimed(item) || isSo && !items.usesPad) {
      painter.drawEdge(canvas, item.area);
    }
    painter.drawFitted(canvas, painter.bold, label, (left + right) / 2, 210.5f, 14.5f, right - left - 24,
        Letters.ROUND_X, Color.WHITE);
  }

  private void drawList(Canvas canvas, float panelLeft) {
    MenuScroll scroll = menu.scroll;
    RectF list = scroll.list;
    int count = showsGeneral ? PARTS[part].length : options.settings.length;
    list.set(panelLeft + 4, 236, layout.right - 4, 620);
    scroll.end = Math.max(0, count * ROW_STEP + 12 - list.height());
    scroll.moveTo(scroll.position);
    boolean canScroll = scroll.end > 0;
    float left = panelLeft + 18;
    float right = layout.right - (canScroll ? 40 : 18);
    float top = list.top + 4 - scroll.position;
    canvas.save();
    canvas.clipRect(list);
    for (int i = 0; i < count; i++) {
      if (showsGeneral) {
        fillGeneralRow(PARTS[part][i]);
      } else {
        fillLevelRow(i);
      }
      drawRow(canvas, left, top, right, top + ROW_HEIGHT);
      row.open = null;
      top += ROW_STEP;
    }
    drawEdge(canvas);
    canvas.restore();
    if (canScroll) { // as large as the list is high
      painter.parts.scrollBar(
          canvas, layout.right - 36, list.top + 2, (list.height() - 8) / 451, scroll.position / scroll.end);
    }
  }

  private void fillLevelRow(int number) {
    int level = options.chosenLevel();
    Setting setting = options.settings[number];
    int index = options.index(level, number);
    row.name = setting.name;
    row.help = setting.help;
    row.label = setting.labels[index];
    row.canGoLower = index > 0;
    row.canGoHigher = index < setting.values.length - 1;
    row.isChanged = options.isChanged(level, number);
    row.step = way -> options.step(number, way);
  }

  private void fillGeneralRow(General wanted) {
    row.isChanged = false;
    switch (wanted) {
      case LAUNCHER_LANGUAGE:
        fillLanguageRow(true);
        break;
      case GAME_LANGUAGE:
        fillLanguageRow(false);
        break;
      case DREAMCAST_LOGO:
        fillLogoRow();
        break;
      case HORNET_SHAKE:
        fillHornetShakeRow();
        break;
      case QUICK_START:
        fillQuickStartRow();
        break;
      case READOUT:
        fillReadoutRow();
        break;
      case UNLOCK_ALL:
        fillUnlockAllRow();
        break;
      case CREDITS:
        fillCreditsRow();
        break;
      case CONTROLS:
        fillControlsRow();
        break;
      case TOUCH_BUTTONS:
        fillTouchButtonsRow();
        break;
      case TOUCH_SHAKE:
        fillTouchShakeRow();
        break;
      case PAD_BUTTONS:
        fillPadButtonsRow();
        break;
      case GRAPHICS_DRIVER:
        fillDriverRow();
        break;
      case RENDERER:
        fillRendererRow();
        break;
      case TOGETHER:
        fillTogetherRow();
        break;
      case PLAYER_NAME:
        fillPlayerNameRow();
        break;
      case FRIEND_CODE:
        fillFriendCodeRow();
        break;
    }
  }

  private void fillLanguageRow(boolean isLauncher) {
    LanguageChoice language = isLauncher ? options.launcherLanguage : options.gameLanguage;
    int index = language.index();
    row.name = say(isLauncher ? "Launcher language" : "Game language");
    row.help = isLauncher ? launcherLanguageHelp() : gameLanguageHelp();
    row.label = language.label();
    row.canGoLower = index > 0;
    row.canGoHigher = index < language.count() - 1;
    row.step = isLauncher ? this::stepLauncherLanguage : language::step;
  }

  private void fillLogoRow() {
    LogoColour colour = options.logoColour;
    row.name = say("Dreamcast logo");
    row.help = say("On AGES. Blue as on PAL consoles, orange as on NTSC. Automatic follows your country.");
    row.label = colour.label();
    row.canGoLower = colour.canStep(-1);
    row.canGoHigher = colour.canStep(1);
    row.step = colour::step;
  }

  private void fillHornetShakeRow() {
    boolean isOn = options.hasHornetShake();
    row.name = say("Hornet shake");
    row.help = say("AGES's car shakes like the Hornet in the arcade game Daytona USA. The faster it goes, the faster it shakes.");
    row.label = say(isOn ? "On" : "Off");
    row.canGoLower = isOn;
    row.canGoHigher = !isOn;
    row.step = this::stepHornetShake;
  }

  private void fillCreditsRow() {
    row.name = say("Credits");
    row.help = say("Who made this app and the game");
    row.label = say("Show");
    row.open = () -> menu.show(MenuView.Page.CREDITS);
  }

  private void fillControlsRow() {
    row.name = say("Touch controls");
    row.help = say(menu.files.art.lacksTouch() ? FilesPage.NO_TOUCH
        : menu.files.art.isOnlyWindows() ? FilesPage.NO_IOS
        : "The buttons, race screen and pause menu of the mobile game or of the Windows version, or steering by tilting your device. A controller always gets the Windows ones.");
    row.label = options.controlsLabel();
    row.canGoLower = options.canStepControls(-1);
    row.canGoHigher = options.canStepControls(1);
    row.step = options::stepControls;
  }

  private void fillTouchButtonsRow() {
    row.name = say("Touch buttons");
    row.help = say("Drag the buttons to where you want them, and make them larger or smaller. For the touch controls chosen above.");
    row.label = say("Edit");
    row.isChanged = options.hasOwnButtonPlaces();
    row.open = () -> menu.show(MenuView.Page.BUTTONS);
  }

  private void fillPadButtonsRow() {
    row.name = say("Controller buttons");
    row.help = say("Choose which button of your controller does what in a race.");
    row.label = say("Edit");
    row.open = () -> menu.show(MenuView.Page.PADS);
  }

  private void fillDriverRow() {
    PlayerDriver driver = options.playerDriver;
    row.name = say("Graphics driver");
    row.help = say(PlayerDriver.isPossible() ? "What draws the game. You can choose a file with another driver, such as Turnip for a Snapdragon."
                                             : "On this Android version the game only runs with the device's own driver.");
    row.label = driver.isUsed() ? driver.name() : say("This device's own");
    row.isChanged = driver.isUsed();
    row.open = PlayerDriver.isPossible() ? menu.host::chooseDriver : () -> {};
  }

  private void fillRendererRow() {
    boolean isDxvk = options.usesDxvk();
    row.name = say("Renderer");
    boolean hasChoice = options.canUseDxvk();
    row.help = say(hasChoice ? "What turns the game's drawing into work for the graphics chip. JustVK was made for this game. If something looks wrong, try DXVK, which was used before."
                             : "What turns the game's drawing into work for the graphics chip. The other one, DXVK, needs Vulkan 1.3, which this device does not have.");
    row.label = isDxvk ? "DXVK" : "JustVK";
    row.canGoLower = isDxvk;
    row.canGoHigher = !isDxvk && hasChoice;
    row.step = this::stepRenderer;
  }

  private boolean stepRenderer(int way) {
    boolean isDxvk = way > 0;
    if (isDxvk == options.usesDxvk() || !options.canUseDxvk()) {
      return false;
    }
    options.setUsesDxvk(isDxvk);
    return true;
  }

  private void fillTogetherRow() {
    Online online = options.online;
    row.name = say("Play together");
    row.help = say(online.hasServer() ? "Race against others, with Matchmaking and Custom Game in the game's menu. Wi-Fi is for devices in the same network, Internet for everywhere. Everyone needs the same mods."
                                      : "Race against others in the same Wi-Fi network, with Matchmaking and Custom Game in the game's menu. Everyone needs the same mods.");
    row.label = online.label();
    row.canGoLower = online.canStep(-1);
    row.canGoHigher = online.canStep(1);
    row.step = online::step;
  }

  private void fillPlayerNameRow() {
    row.name = say("Your name");
    row.help = say("What others see when you play together.");
    row.label = options.online.name();
    row.open = menu.host::chooseName;
  }

  private void fillFriendCodeRow() {
    row.name = say("Friend's code");
    row.help = say("Goes straight to a friend's game. Your friend sees the code in the lobby, under the title.");
    row.label = say("Enter");
    row.open = menu.host::joinFriend;
  }

  private void fillQuickStartRow() {
    boolean isOn = options.hasQuickStart();
    row.name = say("Quick start");
    row.help = say("Skips the logos and the movie: the game goes straight to the title screen.");
    row.label = say(isOn ? "On" : "Off");
    row.canGoLower = isOn;
    row.canGoHigher = !isOn;
    row.step = this::stepQuickStart;
  }

  private void fillReadoutRow() {
    row.name = say("Show numbers");
    row.help = say("At the top of the screen: the frames a second, the memory that the game takes, and how warm the battery is.");
    row.label = options.readoutLabel();
    row.canGoLower = options.canStepReadout(-1);
    row.canGoHigher = options.canStepReadout(1);
    row.step = options::stepReadout;
  }

  private void fillTouchShakeRow() {
    boolean canShake = menu.motor.isThere();
    row.name = say("Touch vibration");
    row.help = say(canShake ? "Your device vibrates when you are hit, land or get a boost. Controllers have their own, at Controller buttons."
                            : "This device has nothing to vibrate with.");
    row.label = canShake ? options.touchShakeLabel() : say("Not possible");
    row.canGoLower = canShake && options.canStepTouchShake(-1);
    row.canGoHigher = canShake && options.canStepTouchShake(1);
    row.step = this::stepTouchShake;
  }

  private void fillUnlockAllRow() {
    boolean isOn = options.hasAllUnlocked();
    row.name = say("Unlock everything");
    row.help = say(
        "All characters, tracks and modes are open. Your own progress is kept apart and comes back when you turn this off.");
    row.label = say(isOn ? "On" : "Off");
    row.canGoLower = isOn;
    row.canGoHigher = !isOn;
    row.step = this::stepUnlockAll;
  }

  private boolean stepHornetShake(int way) {
    boolean on = way > 0;
    if (on == options.hasHornetShake()) {
      return false;
    }
    options.setHornetShake(on);
    return true;
  }

  private boolean stepQuickStart(int way) {
    boolean on = way > 0;
    if (on == options.hasQuickStart()) {
      return false;
    }
    options.setQuickStart(on);
    return true;
  }

  /** Lets the player feel it. */
  private boolean stepTouchShake(int way) {
    if (!menu.motor.isThere() || !options.stepTouchShake(way)) {
      return false;
    }
    menu.motor.tryOut(options.touchShake());
    return true;
  }

  private boolean stepUnlockAll(int way) {
    boolean on = way > 0;
    if (on == options.hasAllUnlocked()) {
      return false;
    }
    options.setAllUnlocked(on);
    return true;
  }

  private boolean stepLauncherLanguage(int way) {
    boolean isChanged = options.launcherLanguage.step(way);
    if (isChanged) {
      menu.post(menu.host::languageChanged);
    }
    return isChanged;
  }

  private String launcherLanguageHelp() {
    return say(options.launcherLanguage.hasPhoneLanguage()
            ? "The language of this start screen. Device follows your device."
            : "The language of this start screen. It does not have your device's language, so Automatic is English.");
  }

  private String gameLanguageHelp() {
    if (!menu.files.hasSpeech(options.gameLanguage.language())) {
      return say("The speech in this language is not on the device yet and stays English. You can get it at Files.");
    }
    return say(options.gameLanguage.hasPhoneLanguage()
            ? "Texts and speech in the game. Device follows your device."
            : "Texts and speech in the game. It does not have your device's language, so Automatic is English.");
  }

  private void addSteps(MenuItem item, Step step, float middle, float right) {
    item.lowerFrom = middle - 8;
    item.lowerUntil = middle + 58;
    item.higherFrom = right - 62;
    item.step = way -> {
      if (step.by(way)) {
        Sound.make(Sound.NAVIGATE);
        menu.tick();
        menu.invalidate();
      }
    };
  }

  /** Draws what is in row. Only the arrows change something; a touch elsewhere explains the setting. */
  private void drawRow(Canvas canvas, float left, float top, float right, float bottom) {
    float middle = left + (right - left) * .46f; // the name is before it, the value after it
    float y = (top + bottom) / 2;
    MenuItem item = items.add(left, top, right, bottom, row.help, row.open);
    item.isInList = true;
    item.isInPanel = true;
    if (row.open == null) {
      addSteps(item, row.step, middle, right);
    }
    if (bottom < menu.scroll.list.top || top > menu.scroll.list.bottom) {
      return;
    }
    // without a pad: the one that is explained at the bottom
    boolean isLit = items.isAimed(item) || !items.usesPad && row.help.equals(items.keptHelp);
    painter.drawButton(canvas, item.area, isLit, false);
    if (isLit) {
      edged.set(item.area);
    }
    painter.drawFitted(canvas, painter.bold, row.name.toUpperCase(Locale.ROOT), left + 20, y + 5.5f, 15.5f,
        middle - left - 56, Letters.FROM_X, Color.WHITE);
    if (row.isChanged) {
      painter.drawPicture(canvas, painter.pictures.star, middle - 20, y, 20, 255);
    }
    if (row.open == null) {
      painter.parts.arrow(canvas, middle + 30, y, -1, row.canGoLower);
      painter.parts.arrow(canvas, right - 34, y, 1, row.canGoHigher);
    }
    painter.parts.value(canvas, middle + 54, top + 6, right - 58, bottom - 6);
    painter.drawFitted(canvas, painter.din, row.label, (middle + 54 + right - 58) / 2, y + 6, 17, right - middle - 140,
        Letters.ROUND_X, Color.WHITE);
  }
}
