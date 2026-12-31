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
}
