package nl.sasrt.menu;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.RectF;
import java.util.List;
import nl.sasrt.mods.Mod;
import nl.sasrt.mods.Mods;

/** The mods that players put on GameBanana, or those on the device: a picture of each, which opens its page (ModPage). */
final class ModsPage extends MenuPage {
  private static final float TOP = 122;
  private static final float BOTTOM = 624;
  private static final float LEAST_WIDE = 262;
  private static final float SPACE = 18;
  private static final float NAMES = 106; // of a card, under the picture
  private static final float SHAPE = 9 / 16f;
  private static final float NAME_HIGH = 15;
  private static final float ABOUT_HIGH = 12.5f;
  private static final float ABOUT_LINE = 18;

  private final RectF picture = new RectF();
  /** What the glowing edge goes round; it is drawn last, as it goes over what is next to it. */
  private final RectF edged = new RectF();
  /** Before the cards are the two buttons. */
  private boolean hasCards;
  /** The one whose page was open, for a pad to go back to. */
  private int opened;

  ModsPage(MenuView menu) {
    super(menu);
  }

  @Override
  int mainItem() {
    return hasCards ? 2 : 0;
  }

  int openedItem() {
    return opened;
  }

  @Override
  void draw(Canvas canvas) {
    Mods mods = menu.host.mods();
    mods.look();
    painter.drawHeading(canvas, say("MODS"), say("Made by players, from GameBanana"));
    drawButtons(canvas, mods);
    List<Mod> shown = mods.shown();
    hasCards = !shown.isEmpty();
    if (shown.isEmpty()) {
      drawNothing(canvas, mods);
    } else {
      drawCards(canvas, mods, shown);
    }
  }

  private void drawButtons(Canvas canvas, Mods mods) {
    float right = layout.right;
    String search = mods.search();
    button(canvas, right - 560, 46, right - 292, 98, search.isEmpty() ? say("SEARCH") : "\"" + painter.bold.known(search) + "\"",
        !search.isEmpty(), say("Looks for a mod or its maker"), menu.host::searchMods);
    button(canvas, right - 280, 46, right, 98, say(mods.showsOwn ? "ALL MODS" : "MY MODS"), mods.showsOwn,
        say(mods.showsOwn ? "Everything on GameBanana for this game" : "The mods that are on this device"), () -> {
          mods.showsOwn = !mods.showsOwn;
          menu.scroll.position = 0;
          menu.invalidate();
        });
  }

  private void drawNothing(Canvas canvas, Mods mods) {
    String why;
    if (!mods.search().isEmpty() && !mods.isLooking()) {
      why = say("There is no mod with that name.");
    } else if (mods.showsOwn) {
      why = say("There are no mods on this device yet.");
    } else {
      why = mods.problem != null ? mods.problem : say("Getting the mods...");
    }
    boolean isWrong = mods.problem != null && !mods.showsOwn;
    float middle = layout.width / 2;
    painter.setTextColour(isWrong ? MenuPainter.GOLD : Color.WHITE);
    painter.wrap(canvas, why, middle, 340, 760, 18, 28, Letters.ROUND_X);
    if (isWrong) {
      button(canvas, middle - 150, 400, middle + 150, 456, say("AGAIN"), true, say("Tries it once more"), () -> {
        mods.tryAgain();
        menu.invalidate();
      });
    }
  }

  private void drawCards(Canvas canvas, Mods mods, List<Mod> shown) {
    MenuScroll scroll = menu.scroll;
    scroll.list.set(layout.left - 8, TOP - 6, layout.right + 8, BOTTOM);
    float room = layout.right - layout.left - 40; // (beside it is the bar)
    int columns = (int) ((room + SPACE) / (LEAST_WIDE + SPACE));
    float wide = (room + SPACE) / columns - SPACE;
    float high = Parts.BAND + (wide - 2 * Parts.BAND) * SHAPE + NAMES;
    int rows = (shown.size() + columns - 1) / columns;
    scroll.end = Math.max(0, rows * (high + SPACE) + 8 - scroll.list.height());
    scroll.moveTo(scroll.position);
    edged.setEmpty();
    canvas.save();
    canvas.clipRect(scroll.list);
    for (int i = 0; i < shown.size(); i++) {
      float left = layout.left + i % columns * (wide + SPACE);
      float top = TOP + i / columns * (high + SPACE) - scroll.position;
      drawCard(canvas, mods, shown.get(i), left, top, wide, high);
    }
    if (!edged.isEmpty()) {
      painter.drawEdge(canvas, edged);
    }
    canvas.restore();
    if (scroll.end > 0) {
      painter.parts.scrollBar(canvas, layout.right - 28, TOP, (BOTTOM - TOP) / 451, scroll.position / scroll.end);
    }
  }

  private void drawCard(Canvas canvas, Mods mods, Mod mod, float left, float top, float wide, float high) {
    int number = items.count();
    MenuItem item = items.add(left, top, left + wide, top + high, say("Shows what this mod does"), () -> {
      opened = number;
      menu.openMod(mod);
    });
    item.isInList = true;
    if (top > BOTTOM || top + high < TOP - 8) {
      return;
    }
    boolean isOn = mods.library.isOn(mod);
    painter.drawWindow(canvas, item.area);
    picture.set(left + Parts.BAND, top + Parts.BAND, left + wide - Parts.BAND, top + high - NAMES);
    Bitmap shown = mod.smallPictures.isEmpty() ? null : mods.picture(mod.smallPictures.get(0));
    painter.drawFilling(canvas, shown, picture);
    float room = wide - 40;
    String name = painter.bold.firstLines(painter.bold.known(mod.name), NAME_HIGH, room, 1).get(0);
    painter.drawFitted(
        canvas, painter.bold, name, left + 20, top + high - 79, NAME_HIGH, room, Letters.FROM_X, Color.WHITE);
    float y = top + high - 57;
    for (String line : painter.din.firstLines(painter.din.known(mod.inShort), ABOUT_HIGH, room, 2)) {
      painter.drawText(canvas, line, left + 20, y, ABOUT_HIGH, Letters.FROM_X, Color.WHITE);
      y += ABOUT_LINE;
    }
    painter.drawFitted(canvas, painter.din, painter.din.known(mod.maker), left + 20, top + high - 18, 12.5f, room,
        Letters.FROM_X, MenuPainter.SOFT);
    if (mods.library.has(mod)) {
      painter.drawPlate(canvas, say(isOn ? "On" : "Off"), left + wide - 44, top + 34, 14,
          isOn ? MenuPainter.GREEN : Color.WHITE);
    }
    if (items.isAimed(item) || items.isDown(item)) {
      edged.set(item.area);
    }
  }
}
