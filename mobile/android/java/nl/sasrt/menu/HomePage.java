package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import nl.sasrt.install.Updater;
import nl.sasrt.settings.Options;
import nl.sasrt.settings.SettingList;

/** The main menu: the logo, and the tabs. */
public final class HomePage extends MenuPage {
  /**
   * The logo's entrance as the game's title screen has it, taken from there picture by picture: second, turned by
   * (degrees), size.
   */
  private static final float[][] ENTRANCE = {{0, 0, 0}, {.1f, 180, .27f}, {.2f, 365, .52f}, {.3f, 560, .8f},
      {.333f, 627, .9f}, {.38f, 690, 1}, {.433f, 723, 1}, {.467f, 728, 1}, {.5f, 723, 1}, {.533f, 718, 1},
      {.567f, 714, 1}, {.6f, 718, 1}, {.633f, 721, 1}, {.667f, 724, 1}, {.7f, 721, 1}, {.733f, 717, 1}, {.767f, 716, 1},
      {.8f, 718, 1}, {.85f, 719.3f, 1}, {.9f, 720, 1}};
  /** Android is still opening the app at first. */
  private static final float WAIT = .35f;

  private static final float BUTTON_WIDTH = 220;
  private static final int TAB_COUNT = 4;
  private static final float TAB_TOP = 520;
  private static final float MOST_OUTSIDE = 44;
  private static final float TAB_HEIGHT = 66;
  private static final float HIGHEST_NAME = 20;
  /** The slant, the ball with what is around it (Parts.tab), and the space between two tabs. */
  private static final float BESIDE_NAME = 30 + 53 + 56 * TAB_HEIGHT / 54 + 6;

  /** When the logo came in, also for a menu that is made anew; 0: it still has to. */
  private static long entranceBegan;

  private final Parts.Ball ball = new Parts.Ball();
  private float firstTab;
  private float tabWidth;
  private float nameHeight;

  HomePage(MenuView menu) {
    super(menu);
  }

  /** Has the logo come in once more. */
  public static void repeatEntrance() {
    entranceBegan = 0;
  }

  @Override
  void draw(Canvas canvas) {
    drawLogo(canvas);
    int level = options.chosenLevel();
    String playHelp = say("Start the game at this level") + ": " + Options.levelName(level) + ", "
        + options.label(level, SettingList.RESOLUTION) + ", "
        + say("up to %s frames a second", options.label(level, SettingList.FRAME_RATE));
    placeTabs(say("PLAY"), say("SETTINGS"), say("MODS"), say("FILES"));
    drawTab(canvas, 0, say("PLAY"), painter.pictures.flag, playHelp, menu.host::play);
    drawTab(canvas, 1, say("SETTINGS"), painter.pictures.gear, say("Picture quality, language and device test"),
        () -> menu.show(MenuView.Page.SETTINGS));
    drawTab(canvas, 2, say("MODS"), painter.pictures.ribbon, say("Other characters and tracks, made by players"),
        () -> menu.show(MenuView.Page.MODS));
    drawTab(canvas, 3, say("FILES"), painter.pictures.card, say("Your own copies of the game"),
        () -> menu.show(MenuView.Page.FILES));
    drawButtons(canvas);
    painter.drawText(canvas, say("Version %s", Updater.version(menu.getContext())), layout.right, 700, 13,
        Letters.UP_TO_X, MenuPainter.SOFT);
  }

  /** What is needed now and then: at the top, with letters that are alike and not higher than those of the tabs. */
  private void drawButtons(Canvas canvas) {
    float high = Math.min(LABEL, nameHeight);
    for (String label : new String[] {say("CREDITS"), say("UPDATES"), say("SAVE LOG"), say("ONLINE")}) {
      high = Math.min(high, LABEL * (BUTTON_WIDTH - BESIDE_LABEL) / painter.bold.width(label, LABEL));
    }
    float left = layout.right - BUTTON_WIDTH;
    button(canvas, left, 46, layout.right, 98, say("CREDITS"), high, false, say("Who made this app and the game"),
        () -> menu.show(MenuView.Page.CREDITS));
    button(canvas, left, 110, layout.right, 162, say("UPDATES"), high, false,
        say("Looks whether there is a new version of this app"), menu.host::lookForUpdate);
    if (status.update != null) { // there is a new one: a star on its corner
      painter.drawPicture(canvas, painter.pictures.star, left + 2, 114, 38, 255);
    }
    button(canvas, layout.left, 46, layout.left + BUTTON_WIDTH, 98, say("SAVE LOG"), high, false,
        say("Puts what happened at the last start in a file, for when something goes wrong"), menu.host::saveLog);
    button(canvas, layout.left, 110, layout.left + BUTTON_WIDTH, 162, say("ONLINE"), high, false,
        say("Race together with others") + ": " + options.online.label(), menu::showOnline);
  }

  private void drawLogo(Canvas canvas) {
    Bitmap logo = painter.pictures.logo;
    float x = layout.width / 2;
    float y = 268;
    float high = Math.min(390, (layout.right - layout.left) / 2);
    if (entranceBegan == 0 && !menu.isAsking()) {
      entranceBegan = System.nanoTime();
    }
    float time = entranceBegan == 0 ? 0 : (System.nanoTime() - entranceBegan) / 1e9f - WAIT;
    if (time >= ENTRANCE[ENTRANCE.length - 1][0]) {
      painter.drawPicture(canvas, logo, x, y, high, 255);
      return;
    }
    if (entranceBegan != 0) {
      menu.postInvalidateOnAnimation();
    }
    if (time <= 0) {
      return;
    }
    int step = 0;
    while (time >= ENTRANCE[step + 1][0]) {
      step++;
    }
    float[] from = ENTRANCE[step];
    float[] to = ENTRANCE[step + 1];
    float part = (time - from[0]) / (to[0] - from[0]);
    float turn = from[1] + (to[1] - from[1]) * part;
    float size = from[2] + (to[2] - from[2]) * part;
    canvas.save();
    canvas.rotate(turn, x, y);
    painter.drawPicture(canvas, logo, x, y, high * size, 255);
    canvas.restore();
  }

  /** All names are as high as the longest can be. Where that is too low, the tabs go on a bit beyond the line under them. */
  private void placeTabs(String... names) {
    float longest = 0;
    for (String name : names) {
      longest = Math.max(longest, painter.bold.width(name, HIGHEST_NAME));
    }
    float wide = layout.right - layout.left;
    float wanted = TAB_COUNT * (longest + BESIDE_NAME);
    float outside = Math.max(0, Math.min(MOST_OUTSIDE, (wanted - wide) / 2));
    firstTab = layout.left - outside;
    tabWidth = (wide + 2 * outside) / TAB_COUNT;
    nameHeight = Math.min(HIGHEST_NAME, HIGHEST_NAME * (tabWidth - BESIDE_NAME) / longest);
  }

  /** A tab: slanted on the left, round where its picture is, cut off on the right. The first is the main one. */
  private void drawTab(Canvas canvas, int number, String name, Bitmap icon, String help, Runnable action) {
    float left = firstTab + tabWidth * number;
    float right = left + tabWidth - 6;
    MenuItem item = items.add(left, TAB_TOP - 14, right, TAB_TOP + 78, help, action);
    boolean isLit = items.usesPad ? items.isAimed(item) : number == 0 || items.isDown(item);
    painter.parts.tab(canvas, left, TAB_TOP, right, TAB_HEIGHT, isLit, ball);
    painter.drawPicture(canvas, icon, ball.x, ball.y, 45 * ball.scale, 255);
    painter.parts.ballShine(canvas, ball.x, ball.y, 31 * ball.scale);
    painter.drawBold(canvas, name, left + 30, TAB_TOP + 43, nameHeight, Letters.FROM_X);
  }
}
