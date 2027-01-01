package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.RectF;
import nl.sasrt.mods.Mod;
import nl.sasrt.mods.Mods;
import nl.sasrt.sound.Sound;

/** One mod: its pictures, what its maker says about it, and getting it, turning it on or off, or removing it. */
final class ModPage extends MenuPage {
  private static final float TOP = 122;
  private static final float BOTTOM = 624;
  private static final float LINE = 25;
  private static final float SHAPE = 9 / 16f;

  private final RectF picture = new RectF();
  private Mod mod;
  private int number; // of the picture that is shown
  /** The picture has the whole screen. */
  private boolean isLarge;
  /** The place of the picture among the page's items. */
  private int pictureItem;

  ModPage(MenuView menu) {
    super(menu);
  }

  void open(Mod shown) {
    mod = shown;
    number = 0;
    isLarge = false;
    menu.host.mods().tryAgain();
  }

  boolean isOpen() {
    return mod != null;
  }

  boolean isLarge() {
    return isLarge;
  }

  /** Back to the page from its picture; whether it was that large. */
  boolean closePicture() {
    boolean was = isLarge;
    isLarge = false;
    if (was) {
      items.focus = pictureItem;
    }
    menu.invalidate();
    return was;
  }

  @Override
  void draw(Canvas canvas) {
    Mods mods = menu.host.mods();
    if (isLarge) {
      drawLargePicture(canvas, mods);
      return;
    }
    Mod.Details page = mods.details(mod);
    painter.drawHeading(canvas, painter.bold.known(mod.name), say("Made by %s", painter.din.known(mod.maker)),
        layout.right - 270); // (beside it is the button)
    float wide = Math.min(560, (layout.right - layout.left) * .46f);
    picture.set(layout.left, TOP, layout.left + wide, BOTTOM);
    painter.drawWindow(canvas, picture);
    float left = layout.left + Parts.BAND;
    float right = layout.left + wide - Parts.BAND;
    float bottom = TOP + Parts.BAND + (right - left) * SHAPE;
    drawMainButton(canvas, mods, page, left + 14, right - 14, bottom);
    drawPicture(canvas, mods, left, right, bottom);
    drawAbout(canvas, page, layout.left + wide + 22);
    button(canvas, layout.right - 250, 46, layout.right, 98, "GAMEBANANA", false,
        say("Opens the page of this mod in your browser"), () -> menu.host.openPage(mod.page()));
  }

  // ---- on the left

  private void drawPicture(Canvas canvas, Mods mods, float left, float right, float bottom) {
    float top = TOP + Parts.BAND;
    picture.set(left, top, right, bottom);
    int count = mod.pictures.size();
    painter.drawFilling(canvas, count == 0 ? null : mods.picture(mod.pictures.get(number)), picture);
    if (count == 0) {
      return;
    }
    String help = items.usesPad && count > 1
        ? say("Left and right: another picture. %s: the whole screen", menu.keys.pressName())
        : say("Shows the picture on the whole screen");
    MenuItem item = items.add(left, top, right, bottom, help, () -> {
      isLarge = true;
      items.focus = 0;
      menu.invalidate();
    });
    pictureItem = item.index;
    letPadTurn(item);
    if (items.isAimed(item)) {
      painter.drawEdge(canvas, item.area);
    }
    drawArrows(canvas, left, right, bottom, items.isAimed(item));
  }

  private void drawLargePicture(Canvas canvas, Mods mods) {
    menu.scroll.list.setEmpty();
    painter.fill.setColor(Color.BLACK);
    picture.set(0, -layout.above, layout.width, MenuLayout.HEIGHT + layout.above);
    canvas.drawRect(picture, painter.fill);
    Bitmap shown = mods.picture(mod.pictures.get(number));
    if (shown != null) {
      painter.drawWhole(canvas, shown, picture);
    }
    letPadTurn(items.add(picture.left, picture.top, picture.right, picture.bottom, "", this::closePicture));
    drawArrows(canvas, layout.left, layout.right, MenuLayout.HEIGHT - 24, items.usesPad);
  }

  /** With a pad the picture is one thing, that left and right change; the arrows on it are for fingers. */
  private void letPadTurn(MenuItem item) {
    if (mod.pictures.size() > 1) {
      item.step = way -> {
        Sound.make(Sound.NAVIGATE);
        turnPicture(way);
      };
    }
  }

  private void turnPicture(int way) {
    int count = mod.pictures.size();
    number = (number + way + count) % count;
    menu.invalidate();
  }

  private void drawArrows(Canvas canvas, float left, float right, float bottom, boolean isLit) {
    int count = mod.pictures.size();
    if (count < 2) {
      return;
    }
    float y = bottom - 30;
    drawArrow(canvas, left + 8, y, -1, isLit);
    drawArrow(canvas, right - 68, y, 1, isLit);
    painter.drawPlate(canvas, number + 1 + " / " + count, (left + right) / 2, y + 12, 14, Color.WHITE);
  }

  private void drawArrow(Canvas canvas, float left, float y, int way, boolean isLit) {
    MenuItem item = items.add(left, y - 26, left + 60, y + 26, say("Another picture"), () -> turnPicture(way));
    item.isForFingers = true;
    painter.parts.ball(canvas, left + 30, y, 23, isLit || items.isDown(item));
    painter.parts.arrow(canvas, left + 30, y, way, true);
  }

  /** What the player most likely wants with it comes first: a pad begins there. */
  private void drawMainButton(
      Canvas canvas, Mods mods, Mod.Details page, float left, float right, float pictureBottom) {
    float top = pictureBottom + 18;
    float bottom = top + 60;
    float middle = (left + right) / 2;
    if (mods.fetching() == mod) {
      button(canvas, left, top, right, bottom, say("STOP") + "   " + (int) (mods.fetched() * 100) + "%", false,
          say("Stops the download"), mods::stop);
      painter.parts.slider(canvas, left + 10, right - 10, bottom + 34, 1.2f, mods.fetched());
      return;
    }
    if (mods.library.has(mod)) {
      boolean isOn = mods.library.isOn(mod);
      button(canvas, left, top, middle - 7, bottom, say(isOn ? "TURN OFF" : "TURN ON"), !isOn,
          say("From the next start of the game on"), () -> turn(mods, !isOn));
      button(canvas, middle + 7, top, right, bottom, say("DELETE"), false,
          say("Removes this mod from the device. The game itself stays as it is."), () -> askToDelete(mods));
      String state = isOn ? say("This mod is on.") : say("This mod is off.");
      if (mods.isSave(mod)) {
        state = isOn ? say("You play on with this progress. Your own comes back when you turn this off.")
                     : say("You play with your own progress.");
      }
      drawState(canvas, state, left, right, bottom, isOn ? MenuPainter.GREEN : Color.WHITE);
      return;
    }
    if (mods.problem != null) {
      button(canvas, left, top, right, bottom, say("AGAIN"), true, say("Tries it once more"), () -> {
        mods.tryAgain();
        menu.invalidate();
      });
      drawState(canvas, mods.problem, left, right, bottom, MenuPainter.GOLD);
    } else if (page == null) {
      drawState(canvas, say("Getting this mod..."), left, right, top, Color.WHITE);
    } else if (page.choices.isEmpty()) {
      drawState(canvas, say("This mod only changes a part of the game that Windows needs. There is nothing for it to do here."), left, right, top, MenuPainter.GOLD);
    } else {
      boolean isNumber = page.choices.get(0).racers > 0;
      button(canvas, left, top, right, bottom,
          isNumber ? say("CHOOSE") : say("DOWNLOAD") + "   " + sizeOf(page.choices.get(0)), true,
          say("Gets this mod and turns it on. The game's own files stay as they are."), () -> choose(mods, page));
      String about = isNumber ? "The app does this by itself, without a download." : "Unpacking goes by itself.";
      if (mods.fetching() != null) {
        about = "Another mod is still being downloaded.";
      } else if (page.isPartlyForWindows) {
        about = "A part of this mod is a program for Windows, and does nothing here.";
      }
      drawState(canvas, say(about), left, right, bottom, Color.WHITE);
    }
  }

  private void drawState(Canvas canvas, String state, float left, float right, float below, int colour) {
    painter.setTextColour(colour);
    painter.wrap(canvas, state, (left + right) / 2, below + 34, right - left - 20, 16, 24, Letters.ROUND_X);
  }

  private static String sizeOf(Mod.Choice choice) {
    return Math.max(1, choice.size >> 20) + " MB";
  }

  /** Some have more than one version, of which the game can have only one at a time. */
  private void choose(Mods mods, Mod.Details page) {
    int count = page.choices.size();
    if (count == 1 || mods.fetching() != null) {
      fetch(mods, page.choices.get(0));
      return;
    }
    String[] names = new String[count + 1];
    Runnable[] actions = new Runnable[count];
    for (int i = 0; i < count; i++) {
      Mod.Choice choice = page.choices.get(i);
      names[i] = painter.bold.known(choice.name);
      actions[i] = () -> fetch(mods, choice);
    }
    names[count] = say("BACK");
    boolean isNumber = page.choices.get(0).racers > 0;
    menu.ask(isNumber ? say("HOW MANY RACERS?") : say("WHICH ONE?"),
        isNumber ? say("Yourself included. In the game itself there are 10.")
                 : say("This mod comes in more than one version."),
        names, actions);
  }

  private void fetch(Mods mods, Mod.Choice choice) {
    mods.fetch(mod, choice);
    menu.invalidate();
  }

  private void turn(Mods mods, boolean on) {
    mods.library.turn(mod, on);
    menu.invalidate();
    menu.host.tellRival(mod);
  }

  private void askToDelete(Mods mods) {
    menu.ask(say("DELETE THIS MOD?"),
        mods.isSave(mod) ? say("What you reached with it goes too. Your own progress stays.")
                         : say("You can download it again later."),
        new String[] {say("DELETE"), say("KEEP IT")}, () -> {
          mods.delete(mod);
          menu.invalidate();
        });
  }

  // ---- on the right

  private void drawAbout(Canvas canvas, Mod.Details page, float left) {
    float right = layout.right;
    painter.drawPanel(canvas, left, TOP, right, BOTTOM, say("ABOUT THIS MOD"));
    painter.drawText(canvas, say("%s times viewed · %s likes", mod.views, mod.likes), left + 26, 200, 15, Letters.FROM_X,
        MenuPainter.SOFT);
    MenuScroll scroll = menu.scroll;
    scroll.list.set(left + 4, 214, right - 4, BOTTOM - 6);
    String about = page == null ? "" : painter.din.known(page.about);
    if (page != null && about.isEmpty()) {
      about = say("Its maker wrote nothing about it.");
    }
    float room = right - left - 90;
    float end = painter.wrap(null, about, 0, 0, room, 16, LINE, Letters.FROM_X);
    scroll.end = Math.max(0, end + 14 - scroll.list.height());
    scroll.moveTo(scroll.position);
    canvas.save();
    canvas.clipRect(scroll.list);
    painter.setTextColour(Color.WHITE);
    painter.wrap(canvas, about, left + 26, 242 - scroll.position, room, 16, LINE, Letters.FROM_X);
    canvas.restore();
    if (scroll.end > 0) {
      painter.parts.scrollBar(
          canvas, right - 38, scroll.list.top + 2, (scroll.list.height() - 8) / 451, scroll.position / scroll.end);
    }
  }
}
