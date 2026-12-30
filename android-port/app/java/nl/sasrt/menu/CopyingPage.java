package nl.sasrt.menu;

import android.graphics.Canvas;
import android.graphics.Color;

/** While the files are copied: how far it is, and the slot machine of the game's loading screen beside it. */
final class CopyingPage extends MenuPage {
  /** The game's saving icon turns once in this many frames, which take so many milliseconds. */
  private static final int ICON_FRAMES = 80;
  private static final int ICON_TIME = 1333;

  /** Null in the plain look. */
  private final SlotMachine slotMachine;

  CopyingPage(MenuView menu) {
    super(menu);
    slotMachine = menu.slotMachine;
  }

  @Override
  void draw(Canvas canvas) {
    if (painter.isPlain) {
      drawPlain(canvas);
    } else {
      drawWithSlotMachine(canvas);
    }
  }

  private String title() {
    return status.isTakingIcon ? say("NEW ICON") : status.isFetchingUpdate ? say("UPDATE")
        : status.isMoving ? say("MOVING") : say("COPYING");
  }

  private String advice() {
    if (status.isTakingIcon) {
      return say("The app now gets the icon of your own version of the game. It closes for that. Open it again afterwards.");
    }
    if (status.isMoving) {
      return say("Moving the game. Keep the app open and the card in.");
    }
    return status.isFetchingUpdate ? say("Downloading. Keep the app open.") : say("Copying. Keep the app open.");
  }

  /** The first piece of the copying, for which the game's own pictures are not there yet. */
  private void drawPlain(Canvas canvas) {
    float middle = layout.width / 2;
    float left = middle - 300;
    float right = middle + 300;
    painter.drawPanel(canvas, left, 200, right, 520, title());
    painter.drawFitted(canvas, painter.din, status.copyingWhat(), middle, 312, 20, 540, Letters.ROUND_X, Color.WHITE);
    String progress = status.copyingProgress();
    if (!progress.isEmpty()) {
      painter.drawFitted(canvas, painter.din, progress, middle, 344, 17, 540, Letters.ROUND_X, MenuPainter.SOFT);
    }
    painter.fill.setColor(0xb3050d33);
    canvas.drawRoundRect(left + 40, 376, right - 40, 404, 6, 6, painter.fill);
    painter.fill.setColor(MenuPainter.CYAN);
    canvas.drawRoundRect(left + 43, 379, left + 43 + 514 * status.copied, 401, 4, 4, painter.fill);
    painter.fill.setColor(Color.BLACK);
    painter.setTextColour(MenuPainter.SOFT);
    painter.wrap(canvas, advice(), middle, 448, 540, 17, 26, Letters.ROUND_X);
  }

  private void drawWithSlotMachine(Canvas canvas) {
    float whole = layout.right - layout.left;
    float panelWidth = Math.max(300, Math.min(520, whole * .37f));
    float scale = Math.min((whole - panelWidth - 40) / SlotMachine.WIDE, 556 / SlotMachine.HIGH);
    float space = whole - panelWidth - SlotMachine.WIDE * scale;
    drawSlotMachine(canvas, layout.left + space / 3, 336 - SlotMachine.HIGH * scale / 2, scale);
    drawProgress(canvas, layout.right - panelWidth - space / 3, panelWidth);
    menu.postInvalidateOnAnimation();
  }

  private void drawSlotMachine(Canvas canvas, float left, float top, float scale) {
    MenuItem item = items.add(left, top, left + SlotMachine.WIDE * scale, top + SlotMachine.HIGH * scale,
        say("Three the same and you win. It is only for fun."), slotMachine::spin);
    item.sound = null;
    canvas.save();
    canvas.translate(left, top);
    canvas.scale(scale, scale);
    slotMachine.draw(canvas);
    canvas.restore();
  }

  private void drawProgress(Canvas canvas, float left, float width) {
    float right = left + width;
    float middle = (left + right) / 2;
    painter.drawPanel(canvas, left, 96, right, 576, title());
    drawSavingIcon(canvas, middle, 250, 1.35f);
    painter.drawFitted(
        canvas, painter.din, status.copyingWhat(), middle, 372, 18, width - 50, Letters.ROUND_X, Color.WHITE);
    painter.drawFitted(
        canvas, painter.din, status.copyingProgress(), middle, 400, 16, width - 50, Letters.ROUND_X, MenuPainter.SOFT);
    if (status.isTakingIcon) {
      drawNewIcon(canvas, left, right);
      return;
    }
    // as the game's own sliders
    float knobLeft = left + 66;
    float knobRight = right - 66;
    float knob = knobLeft + (knobRight - knobLeft) * status.copied;
    painter.parts.slider(canvas, left + 30, right - 30, 450, 1.3f, (knob - left - 30) / (width - 60));
    painter.parts.knob(canvas, knob, 450, 1.3f);
    painter.drawBold(canvas, (int) (status.copied * 100) + "%", knob, 458, 19, Letters.ROUND_X);
    painter.setTextColour(MenuPainter.SOFT);
    painter.wrap(canvas, advice(), middle, 528, width - 40, 16, 24, Letters.ROUND_X);
  }

  /** That the app is replaced; with a button when Android has to be asked, or asked again. */
  private void drawNewIcon(Canvas canvas, float left, float right) {
    float middle = (left + right) / 2;
    boolean isWrong = status.problem != null;
    painter.setTextColour(isWrong ? MenuPainter.GOLD : Color.WHITE);
    painter.wrap(canvas, isWrong ? status.problem : advice(), middle, 414, right - left - 60, 17, 25, Letters.ROUND_X);
    if (status.install != null) {
      button(canvas, left + 40, 506, right - 40, 562, say("INSTALL"), true,
          say("Puts the app with the icon of your own version of the game in the place of this one"), status.install);
    }
  }

  /** The game's saving icon: a ring with a diskette that comes and goes, and a star that runs around it. */
  private void drawSavingIcon(Canvas canvas, float x, float y, float scale) {
    Pictures pictures = painter.pictures;
    float frame = System.nanoTime() / 1000000 % ICON_TIME / (float) ICON_TIME * ICON_FRAMES;
    float shown = frame < 40 ? .6f : .6f * Math.abs(frame - 60) / 20;
    painter.drawPicture(canvas, pictures.saveBack, x, y, 130 * scale, 255);
    painter.drawPicture(canvas, pictures.saveRing, x, y, 138 * scale, 255);
    painter.drawPicture(canvas, pictures.saveDisk, x, y, 48 * scale, (int) (255 * shown));
    canvas.save();
    canvas.rotate(frame * 4.5f, x, y);
    painter.drawPicture(canvas, pictures.saveStar, x, y, 115 * scale, 255);
    canvas.restore();
  }
}
