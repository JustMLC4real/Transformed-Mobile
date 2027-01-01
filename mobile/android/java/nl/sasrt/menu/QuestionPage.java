package nl.sasrt.menu;

import android.graphics.Canvas;
import android.graphics.Color;

/** The question that is over the page, as the game's warnings. */
final class QuestionPage extends MenuPage {
  private static final float HALF_WIDTH = 330;
  private static final float TEXT_ROOM = 2 * HALF_WIDTH - 80;
  private static final float TEXT_HEIGHT = 18;
  private static final float LINE_HEIGHT = 27;
  private static final float BUTTON_STEP = 56;
  private static final float BUTTON_HEIGHT = 42;

  private static final float TYPING_TOP = 18;
  private static final float TYPING_HEIGHT = 208;
  private static final float FIELD_HEIGHT = 50;
  private static final float FIELD_LETTERS = 20;
  private static final long CURSOR_BLINK = 500000000; // ns

  QuestionPage(MenuView menu) {
    super(menu);
  }

  @Override
  void draw(Canvas canvas) {
    Question question = menu.question();
    float entrance = menu.entrance();
    painter.fill.setColor(Color.argb((int) (186 * entrance), 2, 8, 34));
    canvas.drawRect(0, -layout.above, layout.width, MenuLayout.HEIGHT + layout.above, painter.fill);
    painter.fill.setColor(Color.BLACK);
    if (question.typed != null) {
      drawTyping(canvas, question, entrance);
      return;
    }
    int count = question.buttons.length;
    float middle = layout.width / 2;
    float left = middle - HALF_WIDTH;
    float right = middle + HALF_WIDTH;
    float textHeight =
        painter.wrap(null, question.text, middle, 0, TEXT_ROOM, TEXT_HEIGHT, LINE_HEIGHT, Letters.ROUND_X);
    float high = Math.max(330, 86 + textHeight + 26 + count * BUTTON_STEP + 16);
    float top = 360 - high / 2;
    float bottom = top + high;
    float scale = .9f + .1f * entrance;
    canvas.save();
    canvas.scale(scale, scale, middle, 360);
    painter.drawQuestionPanel(canvas, left, top, right, bottom, question.title);
    painter.setTextColour(Color.WHITE);
    painter.wrap(canvas, question.text, middle, top + 86, TEXT_ROOM, TEXT_HEIGHT, LINE_HEIGHT, Letters.ROUND_X);
    for (int i = 0; i < count; i++) {
      int number = i;
      float buttonTop = bottom - 24 - (count - i) * BUTTON_STEP + 8;
      button(canvas, left + 34, buttonTop, right - 34, buttonTop + BUTTON_HEIGHT, question.buttons[i], i == 0, "",
          () -> menu.answer(number));
    }
    canvas.restore();
  }

  /** At the top, where the keyboard leaves it in sight. */
  private void drawTyping(Canvas canvas, Question question, float entrance) {
    float left = layout.isTurned() ? layout.left : layout.width / 2 - HALF_WIDTH;
    float right = left + 2 * HALF_WIDTH;
    float top = TYPING_TOP - layout.above - (1 - entrance) * 40;
    float bottom = top + TYPING_HEIGHT;
    painter.drawPanel(canvas, left, top, right, bottom, question.title);
    float fieldTop = top + 66;
    float fieldBottom = fieldTop + FIELD_HEIGHT;
    items.add(left + 34, fieldTop, right - 34, fieldBottom, "", question.typeOn);
    painter.drawValue(canvas, left + 34, fieldTop, right - 34, fieldBottom);
    String typed = painter.din.known(question.typed.get());
    float middle = (left + right) / 2;
    float y = fieldBottom - 16;
    float room = TEXT_ROOM - 30;
    painter.drawFitted(canvas, painter.din, typed, middle, y, FIELD_LETTERS, room, Letters.ROUND_X, Color.WHITE);
    if (System.nanoTime() / CURSOR_BLINK % 2 == 0) {
      float end = middle + Math.min(painter.din.width(typed, FIELD_LETTERS), room) / 2 + 5;
      painter.fill.setColor(Color.WHITE);
      canvas.drawRect(end, fieldTop + 11, end + 2.5f, fieldBottom - 11, painter.fill);
      painter.fill.setColor(Color.BLACK);
    }
    int count = question.buttons.length;
    float wide = (right - left - 68 - (count - 1) * 12) / count;
    for (int i = 0; i < count; i++) {
      int number = i;
      float buttonLeft = left + 34 + i * (wide + 12);
      button(canvas, buttonLeft, bottom - 24 - BUTTON_HEIGHT, buttonLeft + wide, bottom - 24, question.buttons[i], i == 0,
          "", () -> menu.answer(number));
    }
    menu.postInvalidateDelayed(CURSOR_BLINK / 2000000); // (for the letters as well)
  }
}
