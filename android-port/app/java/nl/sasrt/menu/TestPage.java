package nl.sasrt.menu;

import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.RectF;
import nl.sasrt.settings.DeviceTest;
import nl.sasrt.settings.Options;

/** The phone's test: how it works, and what it found for each level. */
final class TestPage extends MenuPage {
  private static final float TOP = 122;
  private static final float BOTTOM = 624;
  private static final float FIRST_ROW = 206;
  private static final float ROW_STEP = 76;
  private static final float ROW_HEIGHT = 74;

  private final RectF bestArea = new RectF();

  TestPage(MenuView menu) {
    super(menu);
  }

  @Override
  void draw(Canvas canvas) {
    painter.drawHeading(canvas, say("DEVICE TEST"), say("Which level suits your device?"));
    DeviceTest test = options.test();
    float middle = layout.left + 440;
    drawExplanation(canvas, layout.left, middle, test == null);
    float left = middle + 22;
    float right = layout.right;
    painter.drawPanel(canvas, left, TOP, right, BOTTOM, say("RESULT"));
    if (test == null) {
      painter.setTextColour(MenuPainter.SOFT);
      painter.wrap(canvas,
          say("No result yet. After the test you see here how many frames a second to expect at each level."),
          (left + right) / 2, 340, right - left - 120, 19, 32, Letters.ROUND_X);
    } else {
      drawResult(canvas, left, right, test);
    }
  }

  private void drawExplanation(Canvas canvas, float left, float right, boolean isFirstTime) {
    painter.drawPanel(canvas, left, TOP, right, BOTTOM, say("HOW IT WORKS"));
    painter.setTextColour(Color.WHITE);
    painter.wrap(canvas,
        say("The device drives part of a race by itself on one of the heaviest tracks. Now and then the picture stands still: it then tries every level.\n\nTakes about two minutes. Your progress in the game stays as it is.\n\nLet it cool down first when it is hot."),
        left + 28, 208, 390, 17, 28, Letters.FROM_X);
    button(canvas, left + 24, 548, right - 24, 606, isFirstTime ? say("START TEST") : say("TEST AGAIN"), isFirstTime,
        say("Start the test"), menu.host::offerTest);
  }

  private void drawResult(Canvas canvas, float left, float right, DeviceTest test) {
    // (on a screen that is not that wide, away from the buttons)
    float hotX = Math.min(left + (right - left) * .70f, right - 218);
    float coolX = Math.min(left + (right - left) * .52f, hotX - 96);
    painter.drawText(canvas, say("cool"), coolX, 202, 16, Letters.ROUND_X, MenuPainter.SOFT);
    painter.drawText(canvas, say("hot"), hotX, 202, 16, Letters.ROUND_X, MenuPainter.SOFT);
    int best = options.frameRates.bestLevel(test);
    for (int level = 0; level < Options.LEVELS.length; level++) {
      float top = FIRST_ROW + level * ROW_STEP;
      drawLevel(canvas, level, left, top, right, coolX, level == best, test.steadyRate(level));
      if (test.canHave(level)) {
        drawRate(canvas, options.frameRates.at(test, level, false), coolX, top);
        drawRate(canvas, options.frameRates.at(test, level, true), hotX, top);
      } else {
        painter.drawFitted(canvas, painter.bold, say("TOO HEAVY?"), (coolX + hotX) / 2, top + 49, 19, hotX - coolX + 70,
            Letters.ROUND_X, Color.WHITE);
      }
      drawChoice(canvas, level, top, right);
    }
    boolean isProcessorBound = options.frameRates.isProcessorBound(test);
    String conclusion = isProcessorBound
        ? say("The processor sets the pace here: a lower level does not make it faster.")
        : say("Frames a second in the heaviest races, estimated from the test.");
    painter.drawText(canvas, conclusion, (left + right) / 2, 607, 14.5f, Letters.ROUND_X,
        isProcessorBound ? MenuPainter.GOLD : MenuPainter.SOFT);
  }

  private void drawRate(Canvas canvas, int rate, float x, float top) {
    painter.drawBold(canvas, String.valueOf(rate), x, top + 51, 24, Letters.ROUND_X);
  }

  /** steadyRate: the most frames a second that it kept to; only told when it is more than the usual 60. */
  private void drawLevel(
      Canvas canvas, int level, float left, float top, float right, float numbersX, boolean isBest, int steadyRate) {
    String more = steadyRate > 60 ? say("STEADY UP TO %s", steadyRate) : "";
    if (isBest) {
      bestArea.set(left + 18, top + 2, right - 18, top + ROW_HEIGHT - 2);
      painter.parts.thinEdge(canvas, bestArea, MenuPainter.GREEN);
    }
    painter.drawPicture(canvas, painter.pictures.medals[level], left + 58, top + 40, 66, 255);
    painter.drawFitted(canvas, painter.bold, Options.levelName(level), left + 104,
        top + (isBest || !more.isEmpty() ? 37 : 49), 19, numbersX - left - 160, Letters.FROM_X, Color.WHITE);
    if (isBest) {
      painter.drawPicture(canvas, painter.pictures.ribbon, left + 115, top + 57, 24, 255);
    }
    String below = isBest ? say("BEST FIT") + (more.isEmpty() ? "" : " · " + more) : more;
    if (!below.isEmpty()) {
      painter.drawFitted(canvas, painter.bold, below, left + (isBest ? 130 : 104), top + 62.5f, 11.5f,
          numbersX - left - 176, Letters.FROM_X, Color.WHITE);
    }
  }

  /** The button to choose a level; the chosen one looks as what is chosen does in the game's menus. */
  private void drawChoice(Canvas canvas, int level, float top, float right) {
    boolean isChosen = options.chosenLevel() == level;
    MenuItem item = items.add(right - 176, top + 14, right - 28, top + 66, aboutLevel(level), () -> {
      options.choose(level);
      menu.invalidate();
    });
    painter.drawButton(canvas, item.area, isChosen, items.isDown(item));
    if (items.usesPad ? items.isAimed(item) : isChosen) {
      painter.drawEdge(canvas, item.area);
    }
    painter.drawFitted(canvas, painter.bold, say(isChosen ? "CHOSEN" : "CHOOSE"), item.area.centerX(),
        item.area.centerY() + 7.5f, 15, item.area.width() - 22, Letters.ROUND_X, Color.WHITE);
  }
}
